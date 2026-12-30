// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/lc_ether_dma.h"

#include <utility>

#include "cores/mac/lc_ether_window.h"
#include "cores/mac/sonic_mailbox.h"
#include "os/delay.h"

namespace mister::cores::mac {

void LcEtherDma::restart(svc::GuestAddressBits addresses) noexcept {
    TASTY_SEAT_BODY(LcEtherDma);
    addresses_ = addresses;
    seq_ = SonicDmaSeq{};
    stalled_ = false;
    window_.store_slot(LcEtherWindow::kDmaCommand, {});
    window_.store_slot(LcEtherWindow::kDmaStatus, {});
}

bool LcEtherDma::reaches_(GuestAddress at) const noexcept {
    return addresses_ == svc::GuestAddressBits::Bits24 || !at.past_24_bits();
}

bool LcEtherDma::read(GuestAddress at, std::span<std::byte> out) noexcept {
    TASTY_SEAT_BODY(LcEtherDma);
    if (out.empty())
        return true;
    const Cover cover = Cover::of(at, out.size());
    if (cover.length > kMost || !run_(cover, SonicDmaDirection::FromGuest))
        return false;
    window_.copy_out(LcEtherWindow::kTransfer + cover.lead, out);
    return true;
}

bool LcEtherDma::write(GuestAddress at, std::span<const std::byte> data) noexcept {
    TASTY_SEAT_BODY(LcEtherDma);
    if (data.empty())
        return true;
    const Cover cover = Cover::of(at, data.size());
    if (cover.length > kMost)
        return false;

    if (cover.length != infra::ByteCount{data.size()} && !run_(cover, SonicDmaDirection::FromGuest))
        return false;
    window_.copy_in(LcEtherWindow::kTransfer + cover.lead, data);
    return run_(cover, SonicDmaDirection::ToGuest);
}

bool LcEtherDma::run_(const Cover& cover, SonicDmaDirection direction) noexcept {
    if (stalled_ || !reaches_(cover.base))
        return false;
    seq_ = seq_.next();
    window_.store_slot(
        LcEtherWindow::kDmaCommand,
        LcDmaCommand{.seq = seq_, .direction = direction, .at = cover.base, .length = cover.length}
            .word()
    );
    const auto began = clock_.now();
    for (;;) {
        const LcDmaStatus status{window_.load_slot(LcEtherWindow::kDmaStatus)};
        if (status.done(seq_))
            return !status.failed();

        ring_.slurp();
        const auto waited = clock_.now() - began;
        if (waited > kGiveUp) {
            stalled_ = true;
            return false;
        }
        if (waited > kSpin)
            os::sleep_for(kNap);
    }
}

void LcEtherDma::send(std::span<const std::byte> frame) noexcept {
    TASTY_SEAT_BODY(LcEtherDma);
    port_.send(frame);
    sent_.add();
}

infra::Tally LcEtherDma::take_sent() noexcept {
    TASTY_SEAT_BODY(LcEtherDma);
    return std::exchange(sent_, {});
}

}
