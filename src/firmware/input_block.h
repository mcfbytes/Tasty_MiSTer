// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/core_frame_record.h"
#include "app/core_input_binding.h"
#include "app/core_input_facts.h"
#include "app/input/capture_arm.h"
#include "app/input/capture_hit.h"
#include "app/input/host_led_watch.h"
#include "app/input/input_build.h"
#include "app/input/input_decode.h"
#include "app/input/input_emit.h"
#include "app/input/input_gates_cell.h"
#include "app/input/input_main.h"
#include "app/input/input_sample.h"
#include "app/input/joymap_ends.h"
#include "app/input/key_focus.h"
#include "app/input/launcher_key_bridge.h"
#include "app/input/lw_pad_endpoint.h"
#include "app/input/pad_lights.h"
#include "app/input/raw_key_edge.h"
#include "app/input/rumble_players_cell.h"
#include "app/input/wheel_players_cell.h"
#include "app/launcher_state.h"
#include "app/link_router.h"
#include "app/link_rx_channel.h"
#include "app/link_tx_channel.h"
#include "app/option_cell.h"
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
#include "infra/xthread/pause_latch.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"
#include "input_wires.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "seat_stops.h"
#include "os/clock.h"
#include "os/monotonic_clock.h"
#include "proto/status_cell.h"
#include "svc/input/input_rules_cell.h"
#include "svc/input/input_service.h"

namespace mister::fw {

struct InputWiring {
    const BootParts& plat;
    InputWires& wires;
    xthread::DiagLog& diag;
    xthread::WakeFlag& edge_reset;
    xthread::WakeFlag& hotplug;
    xthread::WakeFlag& input_ctrl;
    xthread::WakeRef<SeatTag::Input> input_wake;
    SeatStops& stops;
    xthread::WakeFlag& disk_activity;
    app::LinkRouter& router;
    app::LinkRxChannel<SeatTag::Input>& input_rx;
    app::input::MenuKeyInbox& menu_keys;
    app::RumbleLevelsCell& rumble_levels;
    const app::PadGrantCell& pad_grant;
    app::PadRouteCell& pad_route;
    app::PadLeaseCell& pad_lease;

    const svc::input::InputRulesCell& input_rules;

    const app::CoreFrameCell& core_frames;

    const app::OptionCell& options;

    const proto::StatusCell& status;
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
        const app::input::WheelPlayersCell& wheel_players;
        app::input::InputBuild& build;
        app::input::PadLights& pad_lights;

        infra::OptRef<const app::input::InputSample> sample{};
    };

    explicit InputBlock(const InputWiring& w) noexcept;
    InputBlock(const InputBlock&) = delete;
    InputBlock& operator=(const InputBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept;

    [[nodiscard]] std::optional<app::input::InputMain> make_main(const MainCx& cx) noexcept;

private:
    [[nodiscard]] std::optional<app::input::InputDecode> open_decode_(
        const InputWiring& w
    ) noexcept;
    [[nodiscard]] std::optional<xthread::SeatParkFds<SeatTag::Input>> open_fds_(
        const InputWiring& w
    ) noexcept;
    [[nodiscard]] std::optional<app::input::HostLedWatch> open_led_watch_(
        const InputWiring& w
    ) noexcept;

    InputWires& wires_;
    app::CoreInputBinding core_input_;
    app::input::JoyMapEnds joymap_;
    app::input::InputEmit input_emit_;
    const app::input::InputSample input_sample_;
    app::input::LwPadEndpoint lw_pad_;
    app::input::InputBuild input_build_;
    app::input::PadLights pad_lights_;
    std::optional<app::input::HostLedWatch> led_watch_;

    std::optional<app::input::InputDecode> input_decode_;
    std::optional<xthread::SeatParkFds<SeatTag::Input>> input_fds_;
};

}
