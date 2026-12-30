// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/quadra_ether_raise.h"

#include "cores/mac/quadra_ether_window.h"

namespace mister::cores::mac {

void QuadraEtherRaise::restart() noexcept {
    TASTY_SEAT_BODY(QuadraEtherRaise);
    seq_ = SonicRaiseSeq::of(window_.load_slot(QuadraEtherWindow::kRaise));
    unposted_ = {};
    carried_.fill(seq_);
}

void QuadraEtherRaise::post(SonicWord raised, SonicRingIndex applied) noexcept {
    TASTY_SEAT_BODY(QuadraEtherRaise);
    unposted_ = unposted_.with(raised);
    if (unposted_.zero())
        return;
    if (SonicRaiseSeq::of(window_.load_slot(QuadraEtherWindow::kRaiseTaken)) != seq_)
        return;
    seq_ = seq_.next();
    SonicWord bit{1};
    for (SonicRaiseSeq& last : carried_) {
        last = unposted_.intersects(bit) ? seq_ : last.aged(seq_);
        bit = bit.next_bit();
    }
    window_.store_slot(
        QuadraEtherWindow::kRaise,
        QuadraRaise{.seq = seq_, .causes = unposted_, .applied = applied}.word()
    );
    unposted_ = {};
}

SonicWord QuadraEtherRaise::qualify(SonicWord raised, SonicWord data, SonicRaiseSeq seen) noexcept {
    TASTY_SEAT_BODY(QuadraEtherRaise);
    unposted_ = unposted_.with(raised);
    SonicWord cleared{};
    SonicWord bit{1};
    for (const SonicRaiseSeq last : carried_) {
        if (data.intersects(bit) && !unposted_.intersects(bit) && seen.not_before(last))
            cleared = cleared.with(bit);
        bit = bit.next_bit();
    }
    return cleared;
}

}
