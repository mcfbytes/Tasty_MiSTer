// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui_main.h"

#include "infra/wired_end.h"
#include "app/cmd_fifo.h"
#include "app/config_follower.h"
#include "app/ui_boot_lends.h"
#include "app/event.h"
#include "app/event_dispatch.h"
#include "app/event_sink.h"
#include "app/game_id_pump.h"
#include "app/link_rx_channel.h"
#include "app/mgl_pump.h"
#include "app/launcher/launcher_screen.h"
#include "app/recorder_control.h"
#include "app/replay/replay_feeder.h"
#include "app/save_state_attach.h"
#include "app/screenshot_pump.h"
#include "app/uart_handoff_dispatch.h"
#include "app/uart_mode.h"
#include "app/save_state_ui_ticker.h"
#include "app/ui_write_ticker.h"
#include "app/ui_round_port.h"
#include "app/recents/ui_write_lane.h"
#include "app/video_pump.h"
#include "infra/xthread/coworker.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/opt_ref.h"
#include "ui_roster.h"

#include <optional>

namespace mister::fw {

using infra::wired_end;

UiMain::UiMain(
    app::EventQueue<SeatTag::RT>& events,
    xthread::SeatParkFds<SeatTag::Ui> fds,
    infra::OptRef<app::UartModeController::Handoffs> handoffs,
    const Wiring& wiring,
    xthread::PauseLatch& pause
) noexcept
    : events_(wired_end(events.consumer(), "T-UI: RT event lane consumer minted twice")),
      owner_events_(
          wired_end(wiring.owner_events.consumer(), "T-UI: MAIN event lane consumer minted twice")
      ),
      fifo_(wiring.fifo),
      ui_sink_(wiring.ui_sink),
      ui_round_(wiring.ui_round),
      config_follower_(wiring.config_follower),
      menu_keys_(wiring.menu_keys),
      osd_endpoints_(wiring.osd_endpoints),
      ui_rx_(wiring.link_rx),
      coworkers_{
          .mgl = wiring.mgl,
          .video = wiring.video,
          .launcher = wiring.launcher_screen,
          .terminal = wiring.terminal,
          .shots = wiring.shots,
          .replay = wiring.replay,
          .recorder = wiring.recorder,
          .game_id = wiring.game_id,
          .mt32 = wiring.mt32,
          .cd_notices = wiring.cd_notices,
          .api = wiring.api_desk,
          .owner = wiring.owner_tick
      },
      wake_(fds.wake()),
      stop_(fds.stop()),
      pause_(pause),
      uart_handoffs_(handoffs),
      park_(wake_, stop_, fifo_ ? fifo_->fd() : -1) {
    if (wiring.save_states)
        coworkers_.save_state.emplace(*wiring.save_states);
    if (wiring.ui_writes)
        coworkers_.card_writes.emplace(*wiring.ui_writes, wiring.verdicts);
}

void UiMain::latch(const svc::ConfigSnapshot& boot, const BootLends& lends) {
    if (!config_follower_)
        return;

    const SeatScope seeds_as_ui{SeatTag::Ui};
    config_follower_->latch(
        boot,
        app::UiBootLends{.route = lends.route, .shots = coworkers_.shots, .replay = lends.replay}
    );
}

void UiMain::api_opened() noexcept {

    const SeatScope as_ui{SeatTag::Ui};
    if (config_follower_)
        config_follower_->api_opened();
}

void UiMain::start() noexcept {
    TASTY_SEAT_BODY(UiMain);
    if (ui_round_)
        ui_round_->boot_witness();
    loop_();
}

void UiMain::drain_events_() noexcept {
    while (auto e = events_.pop())
        ui_sink_.deliver_from(*e, SeatTag::RT);
    while (auto e = owner_events_.pop()) {
        ui_sink_.deliver_from(*e, SeatTag::Main);
        infra::dispatch<app::EventReplayRoutes>(*e, coworkers_.replay);
    }
}

void UiMain::serve() noexcept {
    bool link_work = false;

    while (const auto ev = ui_rx_.pop())
        link_work |= fan_.take(*ev, coworkers_.video, ui_round_);
    if (fifo_ && park_.extra_ready())
        (void)fifo_->service();
    ui_serve(ui_slots_of(coworkers_));
    if (uart_handoffs_) {
        while (const auto h = uart_handoffs_->pop())
            infra::dispatch<app::UartHandoffRoutes>(*h, uart_performer_);
    }

    unsigned popped = 0;
    if (ui_round_ && menu_keys_) {
        while (!kKeyDrainBudget.spent(popped)) {
            const auto e = menu_keys_->pop();
            if (!e)
                break;
            ui_round_->on(*e);
            ++popped;
        }
    }
    const bool playlist = coworkers_.mgl && coworkers_.mgl->unfinished();
    const std::optional<app::UiRoundEdge> edge = ui_round_ ? std::optional{ui_round_->round(
                                                                 {.link_events = link_work,
                                                                  .menu_keys = popped > 0,
                                                                  .playlist = playlist,
                                                                  .follower = config_follower_}
                                                             )}
                                                           : std::nullopt;

    for (app::OsdEndpoint& ep : osd_endpoints_)
        ep.serve();
    if (edge)
        ui_round_->publish_edges(*edge);
    if (edge)
        coworkers_.video.note_menu_present(edge->menu_present);
    drain_events_();
}

void UiMain::on_pause() noexcept {
    park_.mute_extra(true);
    while (ui_rx_.pop().has_value())
        paused_link_drops_.add();
    if (ui_round_)
        ui_round_->forget_cells();
    ui_pause(ui_slots_of(coworkers_));
    for (app::OsdEndpoint& ep : osd_endpoints_)
        ep.on_pause();
}

void UiMain::on_resume() noexcept {
    park_.mute_extra(false);
    ui_resume(ui_slots_of(coworkers_));
    for (app::OsdEndpoint& ep : osd_endpoints_)
        ep.on_resume();
    drain_events_();
}

void UiMain::settle() noexcept {
    drain_events_();
    ui_stop(ui_slots_of(coworkers_));
    if (ui_round_)
        ui_round_->settle();
    for (app::OsdEndpoint& ep : osd_endpoints_)
        ep.on_stop();
}

}
