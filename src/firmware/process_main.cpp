// SPDX-License-Identifier: GPL-3.0-or-later
#include "process_main.h"

#include "main_verdict.h"
#include "seat_outcomes.h"
#include "app/link_event_dispatch.h"
#include "app/link_rx_channel.h"
#include "app/session_owner.h"
#include "infra/prelude.h"
#include "app/ui_request_dispatch.h"
#include "infra/message_sum.h"
#include "os/delay.h"
#include "proto/autosave_policy.h"

namespace mister::fw {

ProcessMain::ProcessMain(
    app::SessionOwner& owner,
    const SeatOutcomes& outcomes,
    xthread::SeatParkFds<SeatTag::Main> fds,
    infra::OptRef<const os::EpollSet> doorbells,
    infra::OptRef<ZoneFollow> zone
) noexcept
    : owner_(owner),
      outcomes_(outcomes),
      zone_(zone),
      stop_(fds.stop()),
      park_(fds.wake(), stop_, doorbells ? doorbells->fd() : -1) {}

void ProcessMain::serve_pauses(infra::SeatSet live) noexcept {
    owner_.serve_pauses(live);
}

bool ProcessMain::launcher_chosen() const noexcept {
    return owner_.launcher().has_value();
}

void ProcessMain::retire_lw_at_exit() noexcept {
    owner_.retire_lw_at_exit();
}

void ProcessMain::start() noexcept {
    TASTY_SEAT_BODY(ProcessMain);
    owner_.on_seats_live();
    loop_();

    while (!outcomes_.rt_exited() && owner_.exit_waits_for_save())
        os::sleep_for(proto::kUserPassPoll);
}

void ProcessMain::pass(app::SessionOwner& owner) noexcept {
    seat_assert<SeatTag::Main>(ERR_SITE(), "ProcessMain::pass off MAIN");
    while (const auto e = owner.rx().pop()) {
        infra::dispatch<app::LinkEventRoutes<app::EventSink::Main>>(*e, owner);
    }

    while (const auto req = owner.ui_requests().pop()) {
        infra::dispatch<app::UiRequestRoutes>(*req, owner);
    }
    (void)owner.tick();
}

void ProcessMain::serve() noexcept {
    pass(owner_);
    if (zone_)
        (void)zone_->serve();

    park_.mute_stop(stop_.ever_requested() && !outcomes_.rt_exited() && owner_.hold_exit());
}

bool ProcessMain::idle() const noexcept {
    if (stopping())
        return true;
    if (owner_.rx().size() != 0 || owner_.ui_requests().size() != 0)
        return false;

    if (owner_.reboot_owed())
        return true;
    return owner_.park_acks_empty()
        && !owner_.program_owed()
        && !owner_.rung_pending()
        && !owner_.scanout_unread();
}

infra::ParkTimeout ProcessMain::park_ms() const noexcept {
    return owner_.wake_hint_ms(kMainWakeMs);
}

bool ProcessMain::stopping() const noexcept {
    if (owner_.restart_due())
        return true;
    if (main_verdict(stop_.ever_requested(), outcomes_.rt_exited()) != MainVerdict::Exit)
        return false;
    return outcomes_.rt_exited() || !owner_.exit_waits();
}

}
