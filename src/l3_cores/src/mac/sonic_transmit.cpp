// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/sonic_chip.h"

#include <algorithm>

namespace mister::cores::mac {

namespace {

using Cr = SonicBits::Cr;
using Isr = SonicBits::Isr;
using Rcr = SonicBits::Rcr;
using Tcr = SonicBits::Tcr;

constexpr std::size_t kFcsBytes = sizeof(std::uint32_t);

}

void SonicChip::transmit_chain_() noexcept {
    for (int packets = 0; packets < kChainBudget; ++packets) {
        regs_.set(SonicReg::Ttda, regs_[SonicReg::Ctda]);
        const GuestAddress tda = descriptor_(SonicReg::Utda, SonicReg::Ctda);
        std::size_t word = 1;

        if (revisited_(tda))
            return park_(regs_[SonicReg::Ctda]);

        const SonicWord before = regs_[SonicReg::Tcr];
        Words<4> head{};
        if (!read_words_(tda, head))
            return park_(regs_[SonicReg::Ttda]);
        if (!head[0].zero())
            return park_(regs_[SonicReg::Ctda]);
        regs_.set(SonicReg::Tcr, head[1].masked(Tcr::kTpc));
        regs_.set(SonicReg::Tps, head[2]);
        regs_.set(SonicReg::Tfc, head[3]);
        word += 3;

        if (regs_[SonicReg::Tcr].intersects(Tcr::kPint) && !before.intersects(Tcr::kPint))
            raise_(Isr::kPint);

        std::array<std::byte, kTransmitBuffer> buf{};
        std::size_t length = 0;
        for (std::uint32_t fragment = 0; fragment < regs_[SonicReg::Tfc].v; ++fragment) {
            Words<3> words{};
            if (!read_words_(tda.advanced(words_(word)), words))
                return park_(regs_[SonicReg::Ttda]);
            regs_.set(SonicReg::Tsa0, words[0]);
            regs_.set(SonicReg::Tsa1, words[1]);
            regs_.set(SonicReg::Tfs, words[2]);
            word += 3;

            const std::size_t size = regs_[SonicReg::Tfs].bytes().v;
            if (length + size > kTransmitBuffer - kFcsBytes)
                return park_(regs_[SonicReg::Ttda]);
            if (!bus_.read(
                    address_(SonicReg::Tsa1, SonicReg::Tsa0),
                    std::span(buf).subspan(length, size)
                ))
                return park_(regs_[SonicReg::Ttda]);
            length += size;
        }

        regs_.set(SonicReg::Ctda, regs_[SonicReg::Ctda].advanced(words_(word)));

        const std::span<const std::byte> out = std::span<const std::byte>(buf).first(length);
        if (regs_[SonicReg::Rcr].intersects(Rcr::kLb))
            (void)receive(out);
        else
            bus_.send(out);

        regs_.set_bits(SonicReg::Tcr, Tcr::kPtx);
        const Words<1> status{regs_[SonicReg::Tcr].masked(Tcr::kTps)};
        if (!write_words_(descriptor_(SonicReg::Utda, SonicReg::Ttda), status))
            return park_(regs_[SonicReg::Ttda]);

        if (regs_[SonicReg::Cr].intersects(Cr::kHtx))
            return complete_();

        Words<1> link{};
        if (!read_words_(descriptor_(SonicReg::Utda, SonicReg::Ctda), link))
            return park_(regs_[SonicReg::Ttda]);
        regs_.set(SonicReg::Ctda, link[0]);
        if (link[0].intersects(SonicBits::kEndOfList))
            return complete_();
    }
}

bool SonicChip::revisited_(GuestAddress at) noexcept {
    const auto end = seen_.begin() + static_cast<std::ptrdiff_t>(seen_count_);
    if (std::find(seen_.begin(), end, at) != end)
        return true;
    if (seen_count_ < kSeenMax)
        seen_[seen_count_++] = at;
    return seen_count_ >= kSeenMax;
}

void SonicChip::park_(SonicWord at) noexcept {
    regs_.set(SonicReg::Ctda, at.with(SonicBits::kEndOfList));
    complete_();
}

void SonicChip::complete_() noexcept {
    regs_.clear_bits(SonicReg::Cr, Cr::kTxp);
    raise_(Isr::kTxdn);
    txdn_at_ = model_;
}

}
