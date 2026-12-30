// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/quadra_ether_dma.h"

#include <algorithm>
#include <utility>

#include "cores/mac/sonic_mailbox.h"
#include "infra/span_cut.h"
#include "os/delay.h"

namespace mister::cores::mac {

void QuadraEtherDma::restart() noexcept {
    TASTY_SEAT_BODY(QuadraEtherDma);
    forget();
    seq_ = SonicDmaSeq::of(window_.load_slot(QuadraEtherWindow::kDmaCommand));
}

void QuadraEtherDma::forget() noexcept {
    TASTY_SEAT_BODY(QuadraEtherDma);
    drop_list_();
    owed_.reset();
    begin();
}

void QuadraEtherDma::drop_list_() noexcept {
    listed_ = 0;
    filled_ = {};
}

bool QuadraEtherDma::idle_() noexcept {
    if (!owed_)
        return true;
    const auto done = SonicDmaSeq::of(window_.load_slot(QuadraEtherWindow::kDmaStatus));
    if (done != seq_ && clock_.now() - *owed_ < kForget)
        return false;
    owed_.reset();
    return true;
}

std::optional<infra::ByteOffset> QuadraEtherDma::enqueue_(const QuadraDmaOp& op) noexcept {
    const bool full = listed_ == ops_.size()
        || filled_ + op.span() > QuadraEtherWindow::kTransferBytes;
    if (full && !run_())
        return std::nullopt;

    if (!idle_())
        return std::nullopt;
    ops_[listed_++] = op;
    const infra::ByteOffset place = QuadraEtherWindow::kTransfer
        + (filled_ + op.at.longword_lead());

    constexpr std::size_t kSlotMask = svc::NicSlotWord::kBytes - 1;
    filled_ = infra::ByteCount{((filled_ + op.span()).v + kSlotMask) & ~kSlotMask};
    return place;
}

bool QuadraEtherDma::run_() noexcept {
    if (listed_ == 0)
        return true;
    const auto list = std::span<const QuadraDmaOp>(ops_).first(listed_);
    for (std::size_t i = 0; i < list.size(); ++i)
        window_.store_slot(mailbox_slot(QuadraEtherWindow::kOps, SonicPageSlot{i}), list[i].word());
    seq_ = seq_.next();
    window_.store_slot(
        QuadraEtherWindow::kDmaCommand,
        QuadraDmaCommand{.seq = seq_, .list = list}.word()
    );
    drop_list_();
    const Instant posted = clock_.now();
    for (;;) {
        if (SonicDmaSeq::of(window_.load_slot(QuadraEtherWindow::kDmaStatus)) == seq_)
            return true;

        ring_.slurp();
        const auto waited = clock_.now() - posted;
        if (waited > kGiveUp) {
            owed_ = posted;
            return false;
        }
        if (waited > kSpin)
            os::sleep_for(kNap);
    }
}

bool QuadraEtherDma::fetch_(const QuadraDmaOp& op, std::span<std::byte> out) noexcept {
    const std::optional<infra::ByteOffset> place = enqueue_(op);
    if (!place || !run_())
        return false;
    window_.copy_out(*place, out);
    return true;
}

bool QuadraEtherDma::from_ahead_(GuestAddress at, std::span<std::byte> out) const noexcept {
    if (at < ahead_at_)
        return false;
    const infra::ByteCount skip = ahead_at_.below(at);
    if (skip + infra::ByteCount{out.size()} > ahead_bytes_)
        return false;
    std::ranges::copy(std::span(ahead_).subspan(skip.size(), out.size()), out.begin());
    return true;
}

bool QuadraEtherDma::read(GuestAddress at, std::span<std::byte> out) noexcept {
    TASTY_SEAT_BODY(QuadraEtherDma);
    if (out.empty() || from_ahead_(at, out))
        return true;
    const QuadraDmaOp op{
        .direction = SonicDmaDirection::FromGuest,
        .at = at,
        .bytes = infra::ByteCount{out.size()}
    };
    return op.fits() && fetch_(op, out);
}

bool QuadraEtherDma::read_descriptor(GuestAddress at, std::span<std::byte> out) noexcept {
    TASTY_SEAT_BODY(QuadraEtherDma);
    if (out.size() > ahead_.size())
        return read(at, out);
    if (out.empty() || from_ahead_(at, out))
        return true;
    QuadraDmaOp op{
        .direction = SonicDmaDirection::FromGuest,
        .at = at,
        .bytes = infra::ByteCount{out.size()}
    };
    if (!op.fits())
        return false;
    op.bytes = std::min(kAhead, at.below(QuadraEtherWindow::kRamTop));
    begin();
    if (!fetch_(op, infra::affine::first(std::span(ahead_), op.bytes)))
        return false;
    ahead_at_ = at;
    ahead_bytes_ = op.bytes;
    return from_ahead_(at, out);
}

bool QuadraEtherDma::write(GuestAddress at, std::span<const std::byte> data) noexcept {
    TASTY_SEAT_BODY(QuadraEtherDma);
    if (data.empty())
        return true;
    const QuadraDmaOp op{
        .direction = SonicDmaDirection::ToGuest,
        .at = at,
        .bytes = infra::ByteCount{data.size()}
    };
    if (!op.fits())
        return false;
    begin();
    const std::optional<infra::ByteOffset> place = enqueue_(op);
    if (!place)
        return false;
    window_.copy_in(*place, data);
    return true;
}

void QuadraEtherDma::send(std::span<const std::byte> frame) noexcept {
    TASTY_SEAT_BODY(QuadraEtherDma);
    port_.send(frame);
    sent_.add();
}

infra::Tally QuadraEtherDma::take_sent() noexcept {
    TASTY_SEAT_BODY(QuadraEtherDma);
    return std::exchange(sent_, {});
}

}
