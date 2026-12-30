// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/sonic_chip.h"

#include <algorithm>

#include "infra/byte_view.h"
#include "infra/crc32.h"
#include "infra/endian.h"

namespace mister::cores::mac {

namespace {

using Cr = SonicBits::Cr;
using Isr = SonicBits::Isr;
using Rcr = SonicBits::Rcr;
using Dcr = SonicBits::Dcr;

constexpr std::size_t kRunt = 64;
constexpr std::size_t kFcsBytes = sizeof(std::uint32_t);
constexpr std::byte kPad{0xFF};

}

SonicChip::Receipt SonicChip::receive(std::span<const std::byte> frame) noexcept {
    TASTY_SEAT_BODY(SonicChip);
    bus_.begin();
    if (frame.empty() || frame.size() > kFrameMax)
        return Receipt::Ignored;
    if (!regs_[SonicReg::Cr].intersects(Cr::kRxen)
        || regs_[SonicReg::Isr].intersects(Isr::kRde.with(Isr::kRbe)))
        return Receipt::NoRoom;

    if (regs_[SonicReg::Crda].intersects(SonicBits::kEndOfList)) {
        const GuestAddress link = descriptor_(SonicReg::Urda, SonicReg::Llfa);
        Words<1> next{};
        if (!read_words_(link, next))
            return Receipt::NoRoom;
        regs_.set(SonicReg::Crda, next[0]);
        if (next[0].intersects(SonicBits::kEndOfList))
            return Receipt::NoRoom;
        (void)write_words_(link.advanced(stride_()), Words<1>{});
    }

    regs_.clear_bits(
        SonicReg::Rcr,
        Rcr::kMc.with(Rcr::kBc)
            .with(Rcr::kLpkt)
            .with(Rcr::kCrcr)
            .with(Rcr::kFaer)
            .with(Rcr::kLbk)
            .with(Rcr::kPrx)
    );
    if (!accepts_(frame))
        return Receipt::Ignored;

    std::array<std::byte, kReceiveBuffer> buf{};
    std::ranges::copy(frame, buf.begin());
    const std::uint32_t fcs = infra::crc32_of(infra::byte_cast<const std::uint8_t>(frame));
    infra::store_le<std::uint32_t>(std::span(buf).subspan(frame.size()).first<kFcsBytes>(), fcs);
    const std::size_t length = frame.size() + kFcsBytes;
    const std::size_t padded = regs_[SonicReg::Dcr].intersects(Dcr::kDw)
        ? (length + 3u) & ~std::size_t{3}
        : length;
    std::ranges::fill(std::span(buf).subspan(length, padded - length), kPad);

    if (length < kRunt && !regs_[SonicReg::Rcr].intersects(Rcr::kRnt))
        return Receipt::Ignored;
    regs_.set_bits(SonicReg::Rcr, Rcr::kPrx);
    if (regs_[SonicReg::Rcr].intersects(Rcr::kLb))
        regs_.set_bits(SonicReg::Rcr, Rcr::kLbk);

    regs_.set(SonicReg::Trba0, regs_[SonicReg::Crba0]);
    regs_.set(SonicReg::Trba1, regs_[SonicReg::Crba1]);
    regs_.set(SonicReg::Tbwc0, regs_[SonicReg::Rbwc0]);
    regs_.set(SonicReg::Tbwc1, regs_[SonicReg::Rbwc1]);

    if (!bus_.write(
            address_(SonicReg::Crba1, SonicReg::Crba0),
            std::span<const std::byte>(buf).first(padded)
        ))
        return Receipt::Ignored;

    const infra::ByteCount stored{padded};
    regs_.set_pair(
        SonicReg::Crba0,
        SonicReg::Crba1,
        regs_.pair(SonicReg::Crba0, SonicReg::Crba1).advanced(stored)
    );

    const SonicPair room = regs_.pair(SonicReg::Rbwc0, SonicReg::Rbwc1).less_words_of(stored);
    regs_.set_pair(SonicReg::Rbwc0, SonicReg::Rbwc1, room);
    const bool last = room.below(regs_[SonicReg::Eobc]);
    if (last)
        regs_.set_bits(SonicReg::Rcr, Rcr::kLpkt);

    const GuestAddress rda = descriptor_(SonicReg::Urda, SonicReg::Crda);
    const Words<4> status{
        SonicWord::of_length(infra::ByteCount{length}),
        regs_[SonicReg::Trba0],
        regs_[SonicReg::Trba1],
        regs_[SonicReg::Rsc]
    };
    const Words<1> first{regs_[SonicReg::Rcr]};
    if (!write_words_(rda.advanced(words_(1)), status))
        return Receipt::Ignored;
    regs_.set(SonicReg::Llfa, regs_[SonicReg::Crda].advanced(words_(5)));
    Words<1> link{};
    if (!read_words_(rda.advanced(words_(5)), link))
        return Receipt::Ignored;
    if (!link[0].intersects(SonicBits::kEndOfList))
        (void)write_words_(rda.advanced(words_(6)), Words<1>{});
    if (!write_words_(rda, first))
        return Receipt::Ignored;
    regs_.set(SonicReg::Crda, link[0]);

    if (link[0].intersects(SonicBits::kEndOfList))
        raise_(Isr::kRde);

    if (last) {
        read_rra_(Rra::Refill);
    } else {
        const SonicWord rsc = regs_[SonicReg::Rsc];
        regs_.set(
            SonicReg::Rsc,
            rsc.masked(SonicWord{0xFF00})
                .with(rsc.advanced(infra::ByteCount{1}).masked(SonicWord{0xFF}))
        );
    }

    raise_(Isr::kPktrx);
    pktrx_at_ = model_;
    return Receipt::Taken;
}

bool SonicChip::accepts_(std::span<const std::byte> frame) noexcept {
    const SonicWord rcr = regs_[SonicReg::Rcr];
    if (rcr.intersects(Rcr::kPro))
        return true;
    if (frame.size() < svc::MacAddress::kBytes)
        return false;
    const svc::MacAddress to = svc::MacAddress::at(frame);
    if (to.is_broadcast() && rcr.intersects(Rcr::kAmc.with(Rcr::kBrd))) {
        regs_.set_bits(SonicReg::Rcr, Rcr::kBc);
        return true;
    }
    if (to.is_group() && rcr.intersects(Rcr::kAmc)) {
        regs_.set_bits(SonicReg::Rcr, Rcr::kMc);
        return true;
    }
    const SonicWord enabled = regs_[SonicReg::Ce];
    SonicWord bit{1};
    for (const svc::MacAddress& station : cam_) {
        if (station == to && enabled.intersects(bit))
            return true;
        bit = bit.next_bit();
    }
    return false;
}

}
