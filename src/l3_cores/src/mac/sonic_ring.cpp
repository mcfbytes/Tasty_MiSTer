// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/sonic_ring.h"

#include <utility>

#include "cores/mac/sonic_mailbox.h"

namespace mister::cores::mac {

SonicRingIndex SonicRing::written_() const noexcept {
    return SonicRingIndex::of(window_.load_slot(place_.write_index));
}

void SonicRing::publish() noexcept {
    TASTY_SEAT_BODY(SonicRing);
    window_.store_slot(
        place_.pointers,
        place_.kind == SonicRingPlace::Pointers::ReadAndApplied ? read_.with_applied(applied_)
                                                                : read_.word()
    );
}

void SonicRing::restart() noexcept {
    TASTY_SEAT_BODY(SonicRing);
    stash_.clear();
    read_ = written_();
    applied_ = read_;
    publish();
}

void SonicRing::slurp() noexcept {
    TASTY_SEAT_BODY(SonicRing);
    const SonicRingIndex head = written_();
    if (head == read_)
        return;
    if (read_.past(head)) {
        read_ = SonicRingIndex{};
        applied_ = SonicRingIndex{};
        stash_.clear();
        restarts_.add();
    }
    if (read_.lapped_by(head)) {
        read_ = SonicRingIndex::oldest_under(head);
        overruns_.add();
    }
    for (std::uint32_t n = 0; n < SonicRingIndex::kEntries && read_ != head; ++n) {
        const SonicCommand entry{window_.load_slot(mailbox_slot(place_.entries, read_.slot()))};
        read_ = read_.next();
        if (!stash_.push(Taken{.command = entry, .after = read_}))
            overruns_.add();
    }
    publish();
}

void SonicRing::applied(SonicRingIndex after) noexcept {
    TASTY_SEAT_BODY(SonicRing);
    if (!after.past(read_))
        applied_ = after;
}

void SonicRing::take_counts(svc::NicPoll& into) noexcept {
    TASTY_SEAT_BODY(SonicRing);
    into.overruns.add(std::exchange(overruns_, {}));
    into.restarts.add(std::exchange(restarts_, {}));
}

}
