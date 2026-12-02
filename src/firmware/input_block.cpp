// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_block.h"

#include <string_view>
#include <utility>

#include "app/input/input_decode.h"
#include "infra/prelude.h"

namespace mister::fw {

using namespace mister;

InputBlock::InputBlock(const InputWiring& w) noexcept
    : core_input_{
          app::CoreInputBinding::Ends{core_facts_, w.edge_reset, w.hotplug, w.input_ctrl.kicker()}
      },
      joymap_{
          .arm = capture_arm_,
          .hit = capture_hit_,
          .hotplug = w.hotplug,
          .input_ctrl = w.input_ctrl.kicker()
      },
      input_emit_{
          w.edge_reset,
          w.plat.link,
          w.router,
          w.clock,
          app::input::PadRelayEnds{
              .input_rx = infra::OptRef<app::LinkRxChannel<SeatTag::Input>>{w.input_rx},
              .route = infra::OptRef<const app::PadRouteCell>{w.pad_route}
          }
      },
      lw_pad_(
          app::input::LwPadEndpoint::Wiring{
              .grant = w.pad_grant,
              .route = w.pad_route,
              .lease = w.pad_lease,
              .relay = input_emit_.relay_cell()
          }
      ),
      input_build_{
          w.plat.vfs,
          app::input::InputBuild::Ends{core_facts_, w.hotplug, w.input_ctrl.kicker()},
          w.plat.input_dir
      },
      rt_input_kick_(w.plat.exec.kicker()),
      led_watch_(open_led_watch_(w)),
      input_pipeline_(open_pipeline_(w)),
      input_main_(open_main_(w)) {}

InputBlock::Parts InputBlock::parts() noexcept {
    return Parts{
        .key_focus = key_focus_,
        .gates = gates_cell_,
        .activity = activity_,
        .core_facts = core_facts_,
        .joymap = joymap_,
        .core_input = core_input_,
        .emit = input_emit_,
        .inbox = input_inbox_,
        .rt_kick = rt_input_kick_,
        .rumble_players = rumble_players_,
        .build = input_build_,
        .pipeline = input_pipeline_ ? infra::OptRef<app::input::InputPipeline>{*input_pipeline_}
                                    : infra::OptRef<app::input::InputPipeline>{},
        .main = input_main_ ? infra::OptRef<app::input::InputMain>{*input_main_}
                            : infra::OptRef<app::input::InputMain>{},
    };
}

void InputBlock::latch_cfg(
    std::span<const svc::input::DeadzoneRule> deadzones,
    bool rumble
) noexcept {
    input_build_.set_cfg_deadzone_rules(deadzones);
    if (input_pipeline_)
        input_pipeline_->latch_cfg(deadzones, rumble);
}

void InputBlock::open_seat(ThreadAssembly::SeatMains& mains) noexcept {
    mains.bind(&seated(input_main_, "T-INPUT bound past a refused open"));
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

std::optional<app::input::InputPipeline> InputBlock::open_pipeline_(const InputWiring& w) noexcept {
    const std::optional<app::input::HostLedWatch>& watch = led_watch_;
    const auto led = watch ? infra::OptRef<const app::input::HostLedWatch>{*watch}
                           : infra::OptRef<const app::input::HostLedWatch>{};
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
    return std::optional<app::input::InputPipeline>{
        std::in_place,
        std::move(*fds),
        input_build_,
        input_emit_,
        std::move(*service),
        w.clock,
        app::input::InputDecode::Wiring{
            .diag = w.diag,
            .inbox = input_inbox_,
            .rt_kick = rt_input_kick_,
            .cell = w.launcher_state,
            .keys = w.launcher_keys,
            .menu_keys = w.menu_keys,
            .ctrl = w.input_ctrl,
            .gates = gates_cell_,
            .key_focus = key_focus_,
            .hotplug = w.hotplug,
            .joy_edge_reset = w.edge_reset,
            .activity = activity_,
            .capture_arm = capture_arm_,
            .capture_hit = capture_hit_,
            .rumble_players = rumble_players_,
            .pads = infra::OptRef<app::input::LwPadEndpoint>{lw_pad_},
            .core_facts = core_facts_,
            .rumble_levels = infra::OptRef<const app::RumbleLevelsCell>{w.rumble_levels},
        }
    };
}

std::optional<app::input::InputMain> InputBlock::open_main_(const InputWiring& w) noexcept {
    if (!input_pipeline_)
        return std::nullopt;
    auto park = xthread::ParkFds::create(input_wake_);
    if (!park) {
        w.verdict.refuse("T-INPUT: ParkFds::create", park.error());
        return std::nullopt;
    }
    if (auto watched = input_pipeline_->decode().watch(*park); !watched) {
        w.verdict.refuse("T-INPUT: InputDecode::watch", watched.error());
        return std::nullopt;
    }
    return std::optional<app::input::InputMain>{
        std::in_place,
        input_pipeline_->decode(),
        w.input_rx,
        std::move(*park),
        infra::OptRef{w.main_wake}
    };
}

}
