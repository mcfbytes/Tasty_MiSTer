// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "app/core_input_binding.h"
#include "app/core_input_facts.h"
#include "app/input/capture_arm.h"
#include "app/input/capture_hit.h"
#include "app/input/host_led_watch.h"
#include "app/input/input_build.h"
#include "app/input/input_emit.h"
#include "app/input/input_gates_cell.h"
#include "app/input/input_main.h"
#include "app/input/input_pipeline.h"
#include "app/input/joymap_ends.h"
#include "app/input/key_focus.h"
#include "app/input/launcher_key_bridge.h"
#include "app/input/lw_pad_endpoint.h"
#include "app/input/raw_key_edge.h"
#include "app/input/rumble_players_cell.h"
#include "app/launcher_state.h"
#include "app/link_router.h"
#include "app/link_rx_channel.h"
#include "app/link_tx_channel.h"
#include "app/pad_grant.h"
#include "app/pad_route.h"
#include "app/rumble_levels.h"
#include "boot_parts.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/coalesced_kick.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/diag_log.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/wake_flag.h"
#include "open_verdict.h"
#include "os/clock.h"
#include "os/monotonic_clock.h"
#include "svc/input/deadzone_rule.h"
#include "svc/input/input_service.h"
#include "thread_assembly.h"

namespace mister::fw {

struct InputWiring {
    const BootParts& plat;
    xthread::DiagLog& diag;
    xthread::WakeFlag& edge_reset;
    xthread::WakeFlag& hotplug;
    xthread::WakeFlag& input_ctrl;
    xthread::WakeFlag& main_wake;
    xthread::WakeFlag& disk_activity;
    app::LinkRouter& router;
    app::LinkRxChannel<SeatTag::Input>& input_rx;
    app::input::MenuKeyInbox& menu_keys;
    app::RumbleLevelsCell& rumble_levels;
    const app::PadGrantCell& pad_grant;
    app::PadRouteCell& pad_route;
    app::PadLeaseCell& pad_lease;
    os::MonotonicClock& clock;
    OpenVerdict& verdict;

    infra::OptRef<const app::LauncherStateCell> launcher_state{};
    infra::OptRef<app::input::LauncherKeyBridge> launcher_keys{};
};

class InputBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        app::input::KeyFocusCell& key_focus;
        app::input::InputGatesCell& gates;
        xthread::Counter& activity;
        app::CoreInputCell& core_facts;
        app::input::JoyMapEnds& joymap;
        app::CoreInputBinding& core_input;
        app::input::InputEmit& emit;
        app::LinkTxChannel<SeatTag::Input>& inbox;
        xthread::CoalescedKick<SeatTag::Input, SeatTag::RT>& rt_kick;
        app::input::RumblePlayersCell& rumble_players;
        app::input::InputBuild& build;

        infra::OptRef<app::input::InputPipeline> pipeline{};
        infra::OptRef<app::input::InputMain> main{};
    };

    explicit InputBlock(const InputWiring& w) noexcept;
    InputBlock(const InputBlock&) = delete;
    InputBlock& operator=(const InputBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept;

    void latch_cfg(std::span<const svc::input::DeadzoneRule> deadzones, bool rumble) noexcept;

    void open_seat(ThreadAssembly::SeatMains& mains) noexcept;

private:
    [[nodiscard]] std::optional<app::input::InputPipeline> open_pipeline_(
        const InputWiring& w
    ) noexcept;
    [[nodiscard]] std::optional<app::input::InputMain> open_main_(const InputWiring& w) noexcept;
    [[nodiscard]] std::optional<app::input::HostLedWatch> open_led_watch_(
        const InputWiring& w
    ) noexcept;

    app::input::KeyFocusCell key_focus_;
    app::input::InputGatesCell gates_cell_;
    xthread::Counter activity_;
    app::CoreInputCell core_facts_;
    app::input::CaptureArmCell capture_arm_;
    app::input::CaptureHitCell capture_hit_;
    app::input::RumblePlayersCell rumble_players_;
    app::CoreInputBinding core_input_;
    app::input::JoyMapEnds joymap_;
    app::LinkTxChannel<SeatTag::Input> input_inbox_;
    app::input::InputEmit input_emit_;
    app::input::LwPadEndpoint lw_pad_;
    app::input::InputBuild input_build_;
    xthread::WakeFlag input_wake_{};
    xthread::CoalescedKick<SeatTag::Input, SeatTag::RT> rt_input_kick_;
    std::optional<app::input::HostLedWatch> led_watch_;
    std::optional<app::input::InputPipeline> input_pipeline_;
    std::optional<app::input::InputMain> input_main_;
};

}
