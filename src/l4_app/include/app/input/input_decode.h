// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "app/core_frame_record.h"
#include "app/core_input_facts.h"
#include "app/input/device_input_state.h"
#include "app/input/device_table_loans.h"
#include "app/input/dial_emitter.h"
#include "app/input/input_decode_tally.h"
#include "app/input/autofire.h"
#include "app/input/capture_arm.h"
#include "app/input/bt_idle_cell.h"
#include "app/input/bt_idle_watch.h"
#include "app/input/capture_frame.h"
#include "app/input/capture_hit.h"
#include "app/input/input_capture.h"
#include "app/input/device_roster.h"
#include "app/input/held_keys_cell.h"
#include "app/input/roster_publisher.h"
#include "app/input/input_gates_cell.h"
#include "app/input/input_notice.h"
#include "app/input/kbd_emu_cycle.h"
#include "app/input/kbd_lights.h"
#include "app/input/input_key_counts.h"
#include "app/input/joy_level_emitter.h"
#include "app/input/stick_level_emitter.h"
#include "infra/tally.h"
#include "app/input/input_epoll.h"
#include "app/input/joy_menu_chords.h"
#include "app/input/key_focus.h"
#include "app/input/menu_claim.h"
#include "app/input/menu_edges.h"
#include "app/input/key_router.h"
#include "app/input/ps2_egress.h"
#include "app/input/rumble_players_cell.h"
#include "app/input/joycon_ask_cell.h"
#include "app/input/joycon_gesture.h"
#include "app/input/launcher_key_bridge.h"
#include "app/launcher_state.h"
#include "app/option_cell.h"
#include "app/input/mouse_accumulator.h"
#include "app/input/mouse_divider.h"
#include "app/input/mouse_emu.h"
#include "app/input/pad_egress.h"
#include "app/input/raw_key_edge.h"
#include "app/input/reset_combo_watch.h"
#include "app/input/rumble_relay.h"
#include "app/input/rumble_test.h"
#include "app/input/touchpad_toggle.h"
#include "app/input/wheel_force_relay.h"
#include "app/input/wheel_players_cell.h"
#include "app/rumble_levels.h"
#include "cores/input_sink.h"
#include "cores/input_sink_id.h"
#include "cores/key_policy.h"
#include "infra/xthread/coalesced_kick.h"
#include "infra/xthread/counter.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/xthread/park_fds.h"
#include "infra/park_timeout.h"
#include "infra/xthread/telemetry.h"
#include "infra/prelude.h"
#include "os/clock.h"
#include "os/epoll_set.h"
#include "proto/link_event.h"
#include "proto/ps2_keyboard.h"
#include "proto/ps2_mouse.h"
#include "proto/status_cell.h"
#include "proto/status_word.h"
#include "infra/xthread/wake_flag.h"
#include "hal/thread_map.h"
#include "hal/types.h"
#include "svc/input/device_table.h"
#include "svc/input_gates.h"
#include "svc/input/input_service_counts.h"
#include "svc/input/input_rules_cell.h"
#include "svc/input/input_service.h"
#include "svc/types.h"
#include "infra/seat.h"

namespace mister::infra::xthread {
class DiagLog;
}

namespace mister::app {
template <SeatTag Seat>
class LinkTxChannel;
}

namespace mister::app::input {
class HostLedWatch;
class LwPadEndpoint;

struct InputDecodeCounts {
    infra::Tally rounds{};
    infra::Tally events{};
    infra::Tally keys_published{};
    infra::Tally keys_emitted{};
    infra::Tally mouse_packets{};
    infra::Tally kicks{};
    infra::Tally fd_evictions{};
    infra::Tally registered{};
    svc::JoyMask joy_seen{};
    svc::PlayerMask joy_players{};
    infra::Tally captures{};

    InputKeyCounts keys{};

    svc::input::InputServiceCounts service{};

    svc::input::DialGate::Counts dials{};
};

class InputDecode {
    TASTY_SEAT_RESIDENT(Input);

public:
    static constexpr SeatTag kSeat = SeatTag::Input;

    using Counts = InputDecodeCounts;

    using CountsCell = xthread::Telemetry<Counts, SeatTag::Input>;

    class Fds {
        TASTY_SEAT_EXEMPT(boot);

    public:
        [[nodiscard]] static Ex<Fds> create(
            xthread::WakeFlag& ctrl,
            infra::OptRef<HostLedWatch> led = {}
        ) noexcept;
        Fds(Fds&&) noexcept = default;
        Fds(const Fds&) = delete;
        Fds& operator=(const Fds&) = delete;
        Fds& operator=(Fds&&) = delete;

    private:
        friend class InputDecode;

        explicit Fds(os::EpollSet epoll, infra::OptRef<HostLedWatch> led) noexcept
            : epoll_(std::move(epoll)),
              led_(led) {}

        os::EpollSet epoll_;
        infra::OptRef<HostLedWatch> led_;
    };

    struct Launcher {
        const LauncherStateCell& cell;
        LauncherKeyBridge& keys;
    };

    struct Wiring {
        xthread::DiagLog& diag;
        LinkTxChannel<SeatTag::Input>& inbox;
        xthread::CoalescedKick<SeatTag::Input, SeatTag::RT>& rt_kick;
        std::optional<Launcher> launcher{};
        MenuKeyInbox& menu_keys;

        xthread::WakeFlag& ctrl;

        InputGatesCell& gates;
        const KeyFocusCell& key_focus;
        xthread::WakeFlag& hotplug;
        const xthread::WakeFlag& joy_edge_reset;
        xthread::Counter& activity;
        const CaptureArmCell& capture_arm;
        CaptureHitCell& capture_hit;
        RumblePlayersCell& rumble_players;
        CountsCell& counts;

        infra::OptRef<LwPadEndpoint> pads{};

        const CoreInputCell& core_facts;

        infra::OptRef<const RumbleLevelsCell> rumble_levels{};

        infra::OptRef<const svc::input::InputRulesCell> rules{};
        infra::OptRef<DeviceRosterCell> roster{};
        infra::OptRef<CaptureFrameCell> capture_frame{};
        infra::OptRef<BtIdleCell> bt_idle{};
        infra::OptRef<const xthread::WakeFlag> players_reset{};
        infra::OptRef<InputNoticeCell> notice{};

        infra::OptRef<const CoreFrameCell> core_frames{};

        infra::OptRef<HeldKeysCell> held_keys{};

        infra::OptRef<JoyConAskCell> joycon_ask{};

        infra::OptRef<WheelPlayersCell> wheel_players{};

        infra::OptRef<const OptionCell> options{};

        infra::OptRef<const proto::StatusCell> status{};
    };

    InputDecode(
        Fds fds,
        svc::input::InputService svc,
        DeviceTableLoans& tables,
        const os::IClock& clock,
        Wiring w
    ) noexcept;
    InputDecode(const InputDecode&) = delete;
    InputDecode& operator=(const InputDecode&) = delete;

    void on(const proto::LinkEvent::Ps2Control& c);
    void on(const proto::LinkEvent::Ps2ControlEnded&) noexcept;
    void on(const proto::LinkEvent::KeyboardLeds& w) noexcept;

    void on(const proto::LinkEvent::PolledWord& w) noexcept;
    void on(const proto::LinkEvent::PolledFrame& w) noexcept;

    void end_ps2_control() noexcept;
    void misrouted(const proto::LinkEvent& m) noexcept;

    infra::Tally link_event_misrouted() const noexcept { return link_event_misrouted_; }

    [[nodiscard]] Ex<void> watch(const xthread::SeatParkFds<SeatTag::Input>& fds) noexcept;

    void latch_rules() noexcept;

    void park() noexcept;

    void unpark() noexcept;

    [[nodiscard]] bool parked() const noexcept;

    void stop_pads() noexcept;

    void stop_motors() noexcept;

    [[nodiscard]] bool muted() const noexcept { return muted_; }

    void begin_round();
    void prepare_wait();
    void wait_events(infra::ParkTimeout timeout) noexcept;

    [[nodiscard]] infra::ParkTimeout wait_bound(infra::ParkTimeout timeout) const noexcept;

    [[nodiscard]] bool begin_batch();
    infra::Tally decode_batch();

    Counts counts() const noexcept;

    int epoll_fd() const noexcept { return epoll_.fd(); }

    infra::Tally joy_ui_keys() const noexcept { return menu_edges_.joy_edges(); }

    proto::Ps2Keyboard& keyboard() noexcept { return kbd_; }

    proto::Ps2Mouse& mouse() noexcept { return mouse_; }

    const RumbleRelay& rumble() const noexcept { return rumble_; }

    [[nodiscard]] bool f12_mod_needed() const noexcept { return key_router_.f12_mod_needed(); }

    [[nodiscard]] bool sink_bound() const noexcept { return sink_.has_value(); }

private:
    friend struct InputDecodeTestAccess;

    enum class Reseat : std::uint8_t { Skip, Bridge };

    struct ReadyFd {
        infra::Tally decoded{};
        bool published = false;
        bool lost = false;
    };

    struct EngineRoute {
        bool keys_to_router = true;
        bool osd_combo = true;
        bool pointer = true;
    };

    void rebuild_registrations(Reseat bridge);

    [[nodiscard]] std::optional<svc::DeviceSlot> slot_on_(int fd) const noexcept;

    [[nodiscard]] EngineRoute route_engines_(svc::DeviceSlot slot) noexcept;

    [[nodiscard]] ModeKeyGate mode_key_gate_() const noexcept;

    void apply_kbd_emu_() noexcept;

    void show_mode_on_board_() noexcept;

    void serve_lights_() noexcept;

    void serve_engines_() noexcept;
    void publish_from(
        const svc::input::DeviceReport& r,
        bool is_mouse,
        svc::DeviceSlot slot,
        EngineRoute route
    );

    ReadyFd drain_ready_fd(os::EpollSet::Event e);

    ReadyFd evict_(os::EpollSet::Event e) noexcept;

    bool publish_pads_(bool reported);
    void flush_mouse_();

    void bind_core_facts_() noexcept;

    void serve_sink_() noexcept;

    void expect_maps_() noexcept;

    void take_options_() noexcept;

    void publish_held_keys_() noexcept;

    void take_rumble_levels_() noexcept;

    void kick_for_landed_() noexcept;
    bool apply_requests();

    void publish_gates_() noexcept;

    unsigned take_tables_() noexcept;
    void deregister_devices_() noexcept;

    void take_rules_() noexcept;
    void take_players_reset_() noexcept;

    xthread::WakeFlag& ctrl_;
    InputGatesCell& gates_cell_;
    const KeyFocusCell& key_focus_;
    xthread::WakeFlag& hotplug_;
    const xthread::WakeFlag& joy_edge_reset_;
    xthread::Counter& activity_;
    RumblePlayersCell& rumble_players_;
    KeyFocusCell::Reader focus_reader_{};
    svc::input::InputService svc_;
    DeviceTableLoans::Worker tables_rx_;
    LinkTxChannel<SeatTag::Input>& inbox_;

    xthread::CoalescedKick<SeatTag::Input, SeatTag::RT>& rt_kick_;
    infra::Tally kicked_at_{};

    svc::InputGates gates_{};
    svc::InputGates published_gates_{};

    KeyFocus focus_ = KeyFocus::Core;
    InputDecodeTally tally_{};
    MenuClaim menu_claim_{};
    RumbleRelay rumble_;
    RumbleTest rumble_test_{};
    WheelForceRelay wheel_forces_;
    TouchpadToggle touchpad_toggle_{};
    JoyConGesture joycon_gesture_;
    infra::OptRef<const RumbleLevelsCell> rumble_levels_;
    RumbleLevelsCell::Reader rumble_levels_reader_{};
    RumbleLevels rumble_levels_scratch_{};

    const os::IClock& clock_;
    const CoreInputCell& core_facts_;
    CoreInputCell::Reader core_facts_reader_{};
    CoreInputFacts core_facts_scratch_{};
    CoreInputCell::Reader maps_reader_{};
    CoreInputFacts maps_scratch_{};

    std::array<std::unique_ptr<cores::IInputSink>, infra::ordinal(cores::InputSinkId::kCount)>
        sinks_{};
    infra::OptRef<cores::IInputSink> sink_{};
    std::optional<Launcher> launcher_;
    JoyMenuChords chords_{};

    proto::Ps2Keyboard kbd_{};

    KeyRouter key_router_;

    MenuEdges menu_edges_;

    infra::OptRef<HostLedWatch> led_;
    bool bridging_ = false;
    proto::Ps2Mouse mouse_{};

    MouseDivider mouse_divider_;
    infra::OptRef<LwPadEndpoint> pads_;

    Autofire autofire_;
    DialEmitter dials_;
    MouseEmu mouse_emu_{};
    KbdEmuCycle kbd_emu_{};
    KbdLights lights_{};
    svc::input::LockLeds shown_lights_{};
    ResetComboWatch reset_watch_{};
    infra::OptRef<InputNoticeCell> notice_cell_;
    infra::Tally notice_seq_{};
    std::optional<svc::input::InputNotice> device_notice_{};
    JoyLevelEmitter joy_;
    StickLevelEmitter sticks_;

    InputKeyCounts keys_{};

    Ps2Egress egress_;

    DeviceInputStates devices_{};
    infra::Tally link_event_misrouted_{};

    InputEpoll epoll_;
    svc::Generation seen_gen_{};

    infra::OptRef<const svc::input::InputRulesCell> rules_cell_;
    svc::input::InputRulesCell::Reader rules_reader_{};
    svc::input::InputRules rules_{};
    infra::OptRef<const xthread::WakeFlag> players_reset_;
    xthread::WakeFlag::Cursor players_reset_seen_{};

    RosterPublisher roster_publisher_;

    InputCapture capture_;

    bool level_owed_ = false;

    BtIdleWatch bt_idle_;

    infra::OptRef<HeldKeysCell> held_keys_cell_;
    svc::input::HeldKeys published_held_{};

    infra::OptRef<const OptionCell> option_cell_;
    OptionCell::Reader option_reader_{};
    OptionTable option_scratch_{};

    infra::OptRef<const svc::input::IStickRouting> stick_routing_{};
    infra::OptRef<const proto::StatusCell> status_cell_;
    proto::StatusCell::Reader status_reader_{};
    proto::StatusWord status_{};

    bool muted_ = false;

    Ex<os::EpollSet::Ready> ready_{os::EpollSet::Ready{}};
    bool rebuilt_ = false;

    CountsCell& counts_cell_;
};

static_assert(
    hal::seat_of(hal::kSeatPolicyTable, InputDecode::kSeat).policy == hal::SchedPolicy::Fifo,
    "item: the decode round is the input LATENCY path — a pad "
    "edge must reach the wire before T-RT's next round. On a "
    "SCHED_OTHER row it queues behind every T-DIAG/T-UI runnable and "
    "the coalesced kick buys nothing."
);
static_assert(
    hal::seat_of(hal::kSeatPolicyTable, InputDecode::kSeat).prio
            < hal::seat_of(hal::kSeatPolicyTable, SeatTag::RT).prio
        && !hal::may_share_rt_cpu(InputDecode::kSeat),
    "item: this lane owns a SECOND epoll set and BLOCKS in it. "
    "T-RT's seat has exactly one legal block point (the Executive's "
    "own epoll_wait, reactor/executive.h) and no legal sleep at "
    "all, so seating this lane at T-RT's priority or on T-RT's CPU "
    "puts a second block point on the RT partition."
);
static_assert(
    hal::seat_of(hal::kSeatPolicyTable, InputDecode::kSeat).prio
        > hal::seat_of(hal::kSeatPolicyTable, SeatTag::Prefetch).prio,
    "item: this is the INPUT half of the "
    "kFifoOrder T-INPUT > T-PREFETCH edge — a decode round must PREEMPT a "
    "CHD hunk decode (measured 3.1-11.0 ms), never queue behind "
    "one."
);

}
