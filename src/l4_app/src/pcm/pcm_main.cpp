// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pcm/pcm_main.h"

#include "app/pcm/pcm_command_dispatch.h"
#include "infra/prelude.h"

namespace mister::app::pcm {

infra::Tally PcmMain::drain_() noexcept {
    DrainSink sink{.feeder = feeder_};
    while (const auto c = cmds_.pop())
        infra::dispatch<pcm::PcmCommandRoutes>(*c, sink);
    return sink.discarded;
}

PcmMain::PcmMain(
    PcmRingFeeder& feeder,
    xthread::SeatParkFds<SeatTag::Pcm> fds,
    PcmRingFeeder::Commands& commands,
    xthread::PauseLatch& pause,
    std::optional<Mailbox> mailbox
) noexcept
    : feeder_(feeder),
      mailbox_(std::move(mailbox)),
      wake_(fds.wake()),
      stop_(fds.stop()),
      cmds_(commands),
      pause_(pause),
      park_(wake_, stop_) {}

void PcmMain::start() noexcept {
    TASTY_SEAT_BODY(PcmMain);
    loop_();
}

void PcmMain::serve() noexcept {
    if (stopping())
        return;
    serve_mailbox_();
    if (feeder_.take_park_ask()) {
        (void)drain_();
        feeder_.finish_park();
    }

    while (const auto c = cmds_.pop())
        infra::dispatch<pcm::PcmCommandRoutes>(*c, feeder_);
    if (feeder_.parked())
        return;
    feeder_.fill_pass();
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

    (void)feeder_.take_park_ask();
    paused_cmd_drops_.add(drain_());
    feeder_.park_now();
    if (mailbox_) {
        mailbox_->relay.park_now();
        mailbox_->host.release();
    }
}

void PcmMain::settle() noexcept {

    (void)feeder_.take_park_ask();
    (void)drain_();
    feeder_.release();
    if (mailbox_)
        mailbox_->host.release();
}

bool PcmMain::idle() const noexcept {
    if (stopping())
        return true;
    if (!mailbox_rest_())
        return false;
    if (!feeder_.rest())
        return false;
    return inboxes_empty_();
}

}
