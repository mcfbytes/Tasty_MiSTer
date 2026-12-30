// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/servant_save_hold.h"

#include <utility>

#include "app/event.h"
#include "app/owner_io.h"
#include "infra/error.h"

namespace mister::app {

void ServantSaveHold::say_(OwnerIo& io, InfoId id) const noexcept {
    io.events.push(Event::InfoRequest{.id = id}, Event::Head{ERR_SITE(), {}, kUncaused});
}

void ServantSaveHold::look() noexcept {
    TASTY_SEAT_BODY(ServantSaveHold);
    (void)take_();
}

bool ServantSaveHold::take_() noexcept {
    const auto s = servant_.sample();
    if (!s)
        return false;
    seen_ = s.value;
    if (!waiting_)
        return true;
    if (seen_->saving ? waiting_->failing.has_value() : !failure_stands_(seen_->failed))
        waiting_.reset();
    else if (!seen_->saving && !waiting_->failing)
        waiting_->failing = os::Deadline::in(clock_, kErrorShown);
    return true;
}

bool ServantSaveHold::failure_stands_(infra::Tally failed) const noexcept {
    return waiting_
        && waiting_->failed != failed
        && !(waiting_->failing && waiting_->failing->expired(clock_));
}

bool ServantSaveHold::waits(OwnerIo& io) noexcept {
    TASTY_SEAT_BODY(ServantSaveHold);
    const bool read = take_();
    if (!seen_)
        return false;
    if (!seen_->saving) {
        if (!read)
            return true;
        if (!waiting_)
            return false;
        if (!std::exchange(waiting_->said_failed, true))
            say_(io, InfoId::CartSaveUnwritten);
        return true;
    }
    const infra::Percent now = *seen_->saving;
    if (!waiting_) {
        waiting_ = Waiting{
            .at = now,
            .stalled = os::Deadline::in(clock_, kNoProgressBound),
            .say_again = os::Deadline::immediate(),
            .failed = seen_->failed
        };
        io.tally.servant_save_holds.add();
    } else if (waiting_->at != now) {

        waiting_->at = now;
        waiting_->stalled = os::Deadline::in(clock_, kNoProgressBound);
        waiting_->gave_up.reset();
    }
    if (waiting_->gave_up)
        return !waiting_->gave_up->expired(clock_);
    if (waiting_->stalled.expired(clock_)) {
        waiting_->gave_up = os::Deadline::in(clock_, kErrorShown);
        io.tally.servant_save_expiries.add();
        say_(io, InfoId::CartSaveStalled);
        return true;
    }
    if (waiting_->say_again.expired(clock_)) {
        say_(io, InfoId::SavingCartridge);
        waiting_->say_again = os::Deadline::in(clock_, kSayAgain);
    }
    return true;
}

bool ServantSaveHold::would_wait() const noexcept {
    TASTY_SEAT_BODY(ServantSaveHold);
    const auto s = servant_.sample();
    if (!s && !seen_)
        return false;
    const std::optional<infra::Percent> saving = s ? s.value.saving : seen_->saving;
    if (!saving)
        return !s || failure_stands_(s.value.failed);
    const bool given_up = waiting_
        && !waiting_->failing
        && waiting_->at == *saving
        && waiting_->gave_up
        && waiting_->gave_up->expired(clock_);
    return !given_up;
}

void ServantSaveHold::forget() noexcept {
    TASTY_SEAT_BODY(ServantSaveHold);
    waiting_.reset();
    if (seen_)
        seen_->saving.reset();
}

}
