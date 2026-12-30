// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pcm/pcm_main.h"

#include "app/pcm/pcm_command_dispatch.h"
#include "infra/prelude.h"

namespace mister::app::pcm {

infra::Tally PcmMain::drain_() noexcept {
    DrainSink sink{.worker = worker_};
    while (const auto c = cmds_.pop())
        infra::dispatch<pcm::PcmCommandRoutes>(*c, sink);
    return sink.discarded;
}

PcmMain::PcmMain(const Wiring& w, xthread::SeatParkFds<SeatTag::Pcm> fds) noexcept
    : worker_(w.feed, w.clock, w.vfs),
      feed_(w.feed),
      mailbox_(w.mailbox),
      wake_(fds.wake()),
      stop_(fds.stop()),
      cmds_(w.commands),
      pause_(w.pause),
      park_(wake_, stop_) {}

void PcmMain::start() noexcept {
    TASTY_SEAT_BODY(PcmMain);
    loop_();
}

void PcmMain::serve() noexcept {
    if (stopping())
        return;
    serve_mailbox_();
    if (worker_.take_park_ask()) {
        (void)drain_();
        worker_.finish_park();
    }

    while (const auto c = cmds_.pop())
        infra::dispatch<pcm::PcmCommandRoutes>(*c, worker_);
    if (feed_.worker_parked())
        return;
    worker_.fill_pass();
}

void PcmMain::serve_mailbox_() noexcept {
    if (!mailbox_)
        return;
    mailbox_->host.apply_pending();
    mailbox_->relay.serve_worker(mailbox_->host);
    mailbox_->host.publish_settled();
    mailbox_->host.refill_one();
}

bool PcmMain::mailbox_rest_() const noexcept {
    return !mailbox_ || (mailbox_->relay.worker_idle() && mailbox_->host.rest());
}

void PcmMain::on_pause() noexcept {

    (void)worker_.take_park_ask();
    paused_cmd_drops_.add(drain_());
    worker_.park_now();
    if (mailbox_) {
        mailbox_->relay.park_now();
        mailbox_->host.release();
    }
}

void PcmMain::settle() noexcept {

    (void)worker_.take_park_ask();
    (void)drain_();
    worker_.release();
    if (mailbox_)
        mailbox_->host.release();
}

bool PcmMain::idle() const noexcept {
    if (stopping())
        return true;
    if (!mailbox_rest_())
        return false;
    if (!worker_.rest())
        return false;
    return inboxes_empty_();
}

}
