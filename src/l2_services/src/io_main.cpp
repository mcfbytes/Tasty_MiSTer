// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/io_main.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "infra/prelude.h"
#include "os/raw_monotonic_clock.h"

namespace mister::svc {

IoMain::IoMain(
    xthread::SeatParkFds<SeatTag::Io> fds,
    xthread::PauseLatch& pause,
    const os::EpollSet& doorbells,
    std::unique_ptr<IIoBody> body,
    infra::OptRef<IoPassCell> pass
) noexcept
    : wake_(fds.wake()),
      pause_(pause),
      stop_(fds.stop()),
      body_(std::move(body)),
      pass_cell_(pass),
      park_(wake_, stop_, doorbells.fd()) {}

void IoMain::start() noexcept {
    TASTY_SEAT_BODY(IoMain);
    loop_();
}

void IoMain::serve() noexcept {
    const os::RawMonotonicClock::time_point began = os::RawMonotonicClock::now();
    body_->serve(LaneClass::Deadline);
    if (!body_->deadline_idle()) {
        bulk_deferred_.add();
        bulk_run_ += IoPassCount{1};
        pass_acc_.bulk_run_max = std::max(pass_acc_.bulk_run_max, bulk_run_);
    } else {
        bulk_run_ = IoPassCount{};
        body_->serve(LaneClass::Bulk);
    }

    const std::chrono::nanoseconds took = os::RawMonotonicClock::now() - began;
    const bool longer = took > pass_acc_.max_ns;
    pass_acc_ = pass_acc_.with_pass(took);
    pass_acc_.bulk_deferred = IoPassCount{bulk_deferred_.get()};
    if (pass_cell_ && (longer || pass_acc_.passes.is_multiple_of(kIoPassPublishEvery)))
        pass_cell_->publish(pass_acc_);
}

void IoMain::on_pause() noexcept {
    body_->on_pause();
}

void IoMain::on_resume() noexcept {
    body_->on_resume();
}

void IoMain::settle() noexcept {
    body_->on_stop();
}

bool IoMain::idle() const noexcept {
    return body_->idle() && (!stopping() || body_->may_stop());
}

bool IoMain::quiescent() const noexcept {
    return body_->quiescent();
}

}
