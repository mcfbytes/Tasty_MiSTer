// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_block.h"

#include <string_view>
#include <utility>

#include "app/input/input_decode.h"
#include "infra/prelude.h"
#include "wires.h"

namespace mister::fw {

using namespace mister;

InputBlock::InputBlock(const InputWiring& w) noexcept
    : wires_(w.wires),
      core_input_{app::CoreInputBinding::Ends{
          w.wires.core_facts_,
          w.edge_reset,
          w.hotplug,
          w.input_ctrl.kicker()
      }},
      joymap_{
          .arm = w.wires.capture_arm_,
          .hit = w.wires.capture_hit_,
          .frame = w.wires.capture_frame_,
          .hotplug = w.hotplug,
          .input_ctrl = w.input_ctrl.kicker()
      },
      input_emit_{
          w.edge_reset,
          w.router,
          w.clock,
          w.wires.emit_cells_,
          app::input::PadRelayEnds{
              .input_rx = infra::OptRef<app::LinkRxChannel<SeatTag::Input>>{w.input_rx},
              .route = infra::OptRef<const app::PadRouteCell>{w.pad_route}
          }
      },
      input_sample_{
          .decode = infra::OptRef<const app::input::InputDecode::CountsCell>{w.wires
                                                                                 .decode_counts_},
          .emit = infra::OptRef<const app::input::InputEmit::CountsCell>{w.wires.emit_cells_
                                                                             .counts},
          .gates = infra::OptRef<const app::input::InputGatesCell>{w.wires.gates_cell_}
      },
      lw_pad_(
          app::input::LwPadEndpoint::Wiring{
              .grant = w.pad_grant,
              .route = w.pad_route,
              .lease = w.pad_lease,
              .relay = w.wires.emit_cells_.relay
          }
      ),
      input_build_{
          w.plat.vfs,
          app::input::InputBuild::Ends{
              .facts = w.wires.core_facts_,
              .hotplug = w.hotplug,
              .input_ctrl = w.input_ctrl.kicker(),
              .rules = infra::OptRef<const svc::input::InputRulesCell>{w.input_rules},
              .joycon_ask = infra::OptRef<const app::input::JoyConAskCell>{w.wires.joycon_ask_}
          },
          w.plat.input_dir
      },
      pad_lights_{w.wires.device_roster_},
      led_watch_(open_led_watch_(w)),
      input_decode_(open_decode_(w)),
      input_fds_(open_fds_(w)) {}

InputBlock::Parts InputBlock::parts() noexcept {
    return Parts{
        .key_focus = wires_.key_focus_,
        .gates = wires_.gates_cell_,
        .activity = wires_.activity_,
        .core_facts = wires_.core_facts_,
        .joymap = joymap_,
        .core_input = core_input_,
        .emit = input_emit_,
        .inbox = wires_.input_inbox_,
        .rt_kick = wires_.rt_input_kick_,
        .rumble_players = wires_.rumble_players_,
        .wheel_players = wires_.wheel_players_,
        .build = input_build_,
        .pad_lights = pad_lights_,
        .sample = input_decode_ ? infra::OptRef<const app::input::InputSample>{input_sample_}
                                : infra::OptRef<const app::input::InputSample>{},
    };
}

std::optional<app::input::HostLedWatch> InputBlock::open_led_watch_(const InputWiring& w) noexcept {
    const std::string_view node = w.plat.kernel.activity_led;
    if (node.empty())
        return std::nullopt;
    auto watch = app::input::HostLedWatch::open(node, w.disk_activity);
    if (!watch) {
        w.verdict.refuse("T-INPUT: HostLedWatch::open", watch.error());
        return std::nullopt;
    }
    return std::optional<app::input::HostLedWatch>{std::in_place, std::move(*watch)};
}

std::optional<app::input::InputDecode> InputBlock::open_decode_(const InputWiring& w) noexcept {
    auto& watch = led_watch_;
    const auto led = watch ? infra::OptRef<app::input::HostLedWatch>{*watch}
                           : infra::OptRef<app::input::HostLedWatch>{};
    auto fds = app::input::InputDecode::Fds::create(w.input_ctrl, led);
    if (!fds) {
        w.verdict.refuse("T-INPUT: InputDecode::Fds::create", fds.error());
        return std::nullopt;
    }
    auto service = svc::input::InputService::open(input_build_.enumerator().input_dir());
    if (!service) {
        w.verdict.refuse("T-INPUT: HotplugWatch::open", service.error());
        return std::nullopt;
    }
    std::optional<app::input::InputDecode::Launcher> launcher{};
    if (w.launcher_state && w.launcher_keys)
        launcher.emplace(
            app::input::InputDecode::Launcher{.cell = *w.launcher_state, .keys = *w.launcher_keys}
        );
    return std::optional<app::input::InputDecode>{
        std::in_place,
        std::move(*fds),
        std::move(*service),
        input_build_.tables(),
        w.clock,
        app::input::InputDecode::Wiring{
            .diag = w.diag,
            .inbox = w.wires.input_inbox_,
            .rt_kick = w.wires.rt_input_kick_,
            .launcher = launcher,
            .menu_keys = w.menu_keys,
            .ctrl = w.input_ctrl,
            .gates = w.wires.gates_cell_,
            .key_focus = w.wires.key_focus_,
            .hotplug = w.hotplug,
            .joy_edge_reset = w.edge_reset,
            .activity = w.wires.activity_,
            .capture_arm = w.wires.capture_arm_,
            .capture_hit = w.wires.capture_hit_,
            .rumble_players = w.wires.rumble_players_,
            .counts = w.wires.decode_counts_,
            .pads = infra::OptRef<app::input::LwPadEndpoint>{lw_pad_},
            .core_facts = w.wires.core_facts_,
            .rumble_levels = infra::OptRef<const app::RumbleLevelsCell>{w.rumble_levels},
            .rules = infra::OptRef<const svc::input::InputRulesCell>{w.input_rules},
            .roster = infra::OptRef<app::input::DeviceRosterCell>{w.wires.device_roster_},
            .capture_frame = infra::OptRef<app::input::CaptureFrameCell>{w.wires.capture_frame_},
            .bt_idle = infra::OptRef<app::input::BtIdleCell>{w.wires.bt_idle_},
            .players_reset = infra::OptRef<const xthread::WakeFlag>{w.wires.players_reset_},
            .notice = infra::OptRef<app::input::InputNoticeCell>{w.wires.input_notice_},
            .core_frames = infra::OptRef<const app::CoreFrameCell>{w.core_frames},
            .held_keys = infra::OptRef<app::input::HeldKeysCell>{w.wires.held_keys_},
            .joycon_ask = infra::OptRef<app::input::JoyConAskCell>{w.wires.joycon_ask_},
            .wheel_players = infra::OptRef<app::input::WheelPlayersCell>{w.wires.wheel_players_},
            .options = infra::OptRef<const app::OptionCell>{w.options},
            .status = infra::OptRef<const proto::StatusCell>{w.status},
        }
    };
}

std::optional<xthread::SeatParkFds<SeatTag::Input>> InputBlock::open_fds_(
    const InputWiring& w
) noexcept {
    if (!input_decode_)
        return std::nullopt;
    auto park = w.stops.open(w.input_wake);
    if (!park) {
        w.verdict.refuse("T-INPUT: ParkFds::create", park.error());
        return std::nullopt;
    }
    if (auto watched = input_decode_->watch(*park); !watched) {
        w.verdict.refuse("T-INPUT: InputDecode::watch", watched.error());
        return std::nullopt;
    }
    return std::optional<xthread::SeatParkFds<SeatTag::Input>>{std::in_place, std::move(*park)};
}

std::optional<app::input::InputMain> InputBlock::make_main(const MainCx& cx) noexcept {
    if (!input_decode_ || !input_fds_)
        return std::nullopt;
    return std::optional<app::input::InputMain>{
        std::in_place,
        *input_decode_,
        cx.wires.device.input_rx_,
        std::move(*input_fds_),
        cx.wires.pauses.input()
    };
}

}
