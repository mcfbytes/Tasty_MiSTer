// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/sonic_chip.h"

namespace mister::cores::mac {

namespace {

using Cr = SonicBits::Cr;
using Isr = SonicBits::Isr;
using Rcr = SonicBits::Rcr;
using Tcr = SonicBits::Tcr;
using Dcr = SonicBits::Dcr;

constexpr SonicWord kRevision{6};

constexpr SonicWord kEobcReset{0x02F8};

[[nodiscard]] svc::MacAddress station_of(
    SonicWord first,
    SonicWord second,
    SonicWord third
) noexcept {
    return svc::MacAddress{
        .bytes = {
            first.low_byte(),
            first.high_byte(),
            second.low_byte(),
            second.high_byte(),
            third.low_byte(),
            third.high_byte()
        }
    };
}

}

void SonicChip::power_on(svc::GuestAddressBits addresses) noexcept {
    TASTY_SEAT_BODY(SonicChip);
    addresses_ = addresses;
    regs_.clear();
    regs_.set(SonicReg::Sr, kRevision);
    reset();
}

void SonicChip::reset() noexcept {
    TASTY_SEAT_BODY(SonicChip);
    isr_seen_ = SonicWord{0xFFFF};
    regs_.set(SonicReg::Cr, Cr::kRst.with(Cr::kStp).with(Cr::kRxdis));
    regs_.clear_bits(SonicReg::Dcr, Dcr::kExbus.with(Dcr::kLbr));
    regs_.clear_bits(SonicReg::Rcr, Rcr::kRnt.with(Rcr::kBrd).with(Rcr::kLb));
    regs_.set_bits(SonicReg::Tcr, Tcr::kNcrs.with(Tcr::kPtx));
    regs_.clear_bits(SonicReg::Tcr, Tcr::kTpc.with(Tcr::kBcm));
    regs_.set(SonicReg::Imr, {});
    regs_.set(SonicReg::Isr, {});
    raised_ = {};
    regs_.set(SonicReg::Eobc, kEobcReset);
    regs_.set(SonicReg::Ce, {});
    regs_.set(SonicReg::Rsc, {});
    regs_.set(SonicReg::Dcr2, {});
}

void SonicChip::write(SonicReg reg, SonicWord data) noexcept {
    TASTY_SEAT_BODY(SonicChip);
    bus_.begin();
    if (reg == SonicReg::Cr) {
        const SonicWord cr = regs_[SonicReg::Cr];
        if (cr.intersects(Cr::kRst)) {
            if (!data.intersects(Cr::kRst))
                regs_.clear_bits(SonicReg::Cr, Cr::kRst);
        } else if (data.intersects(Cr::kRst)) {
            regs_.clear_bits(SonicReg::Cr, Cr::kLcam.with(Cr::kRrra).with(Cr::kTxp).with(Cr::kHtx));
            regs_.set_bits(SonicReg::Cr, Cr::kRst.with(Cr::kRxdis));
        } else {
            const SonicWord set = data.masked(SonicRegisterFile::mask_of(reg));
            const SonicWord asked = cr.intersects(Cr::kTxp) ? set.without(Cr::kTxp) : set;
            regs_.set_bits(SonicReg::Cr, set);
            command_(asked);
        }
        return;
    }
    if (reg == SonicReg::Isr) {
        acknowledge_(data);
        return;
    }

    if (reg == SonicReg::Crct || reg == SonicReg::Faet || reg == SonicReg::Mpt) {
        regs_.set(reg, data.inverted());
        return;
    }
    regs_.write_masked(reg, data);
}

const SonicShadows& SonicChip::shadows() noexcept {
    TASTY_SEAT_BODY(SonicChip);
    isr_seen_ = isr_seen_.with(regs_[SonicReg::Isr]);
    return regs_.words();
}

bool SonicChip::int_line() const noexcept {
    return regs_[SonicReg::Isr].masked(regs_[SonicReg::Imr]).intersects(Isr::kLine);
}

bool SonicChip::transmitting() const noexcept {
    return regs_[SonicReg::Cr].intersects(Cr::kTxp);
}

void SonicChip::continue_transmit() noexcept {
    TASTY_SEAT_BODY(SonicChip);
    bus_.begin();
    if (regs_[SonicReg::Cr].masked(Cr::kTxp.with(Cr::kRst)) == Cr::kTxp)
        transmit_chain_();
}

void SonicChip::tick(std::chrono::microseconds elapsed) noexcept {
    TASTY_SEAT_BODY(SonicChip);
    if (elapsed.count() <= 0)
        return;
    model_ += elapsed;
    if (!regs_[SonicReg::Cr].intersects(Cr::kSt))
        return;
    const SonicPair left = regs_.pair(SonicReg::Wt0, SonicReg::Wt1);
    if (left.zero())
        return;
    const SonicPair after = left.after(elapsed);
    if (after.zero())
        raise_(Isr::kTc);
    regs_.set_pair(SonicReg::Wt0, SonicReg::Wt1, after);
}

void SonicChip::command_(SonicWord asked) noexcept {
    if (asked.intersects(Cr::kHtx))
        regs_.clear_bits(SonicReg::Cr, Cr::kTxp);
    if (asked.intersects(Cr::kTxp)) {
        regs_.clear_bits(SonicReg::Cr, Cr::kHtx);
        seen_count_ = 0;
        transmit_chain_();
    }
    if (asked.intersects(Cr::kRxdis))
        regs_.clear_bits(SonicReg::Cr, Cr::kRxen);
    if (asked.intersects(Cr::kRxen))
        regs_.clear_bits(SonicReg::Cr, Cr::kRxdis);
    if (asked.intersects(Cr::kStp))
        regs_.clear_bits(SonicReg::Cr, Cr::kSt);
    if (asked.intersects(Cr::kSt))
        regs_.clear_bits(SonicReg::Cr, Cr::kStp);
    if (asked.intersects(Cr::kRrra))
        read_rra_(Rra::Command);
    if (asked.intersects(Cr::kLcam))
        load_cam_();
}

void SonicChip::acknowledge_(SonicWord data) noexcept {
    if (rule_ == SonicAcknowledge::InFabric) {

        const SonicWord held = regs_[SonicReg::Isr];
        regs_.clear_bits(SonicReg::Isr, data.masked(SonicRegisterFile::mask_of(SonicReg::Isr)));
        if (held.masked(data).intersects(Isr::kRbe))
            read_rra_(Rra::Refill);
        return;
    }
    const SonicWord acked = data.masked(isr_seen_);
    isr_seen_ = isr_seen_.without(acked);
    if (regs_[SonicReg::Isr].intersects(Isr::kRbe) && acked.intersects(Isr::kRbe))
        read_rra_(Rra::Refill);
    const SonicWord was = regs_[SonicReg::Isr];
    regs_.clear_bits(SonicReg::Isr, acked.masked(SonicRegisterFile::mask_of(SonicReg::Isr)));
    const SonicWord taken = was.masked(acked);
    redeliver_(taken, Isr::kPktrx, pktrx_at_);
    redeliver_(taken, Isr::kTxdn, txdn_at_);
}

void SonicChip::redeliver_(
    SonicWord acked,
    SonicWord cause,
    std::optional<std::chrono::microseconds>& stamp
) noexcept {
    if (!acked.intersects(cause) || !stamp || model_ - *stamp >= kRedeliverWithin)
        return;
    raise_(cause);
    stamp.reset();
}

void SonicChip::read_rra_(Rra why) noexcept {
    Words<4> entry{};
    if (!read_words_(address_(SonicReg::Urra, SonicReg::Rrp), entry))
        return;
    regs_.set(SonicReg::Crba0, entry[0]);
    regs_.set(SonicReg::Crba1, entry[1]);
    regs_.set(SonicReg::Rbwc0, entry[2]);
    regs_.set(SonicReg::Rbwc1, entry[3]);

    regs_.set(SonicReg::Rrp, regs_[SonicReg::Rrp].advanced(words_(entry.size())));
    if (regs_[SonicReg::Rrp] == regs_[SonicReg::Rea])
        regs_.set(SonicReg::Rrp, regs_[SonicReg::Rsa]);
    if (regs_[SonicReg::Rrp] == regs_[SonicReg::Rwp])
        raise_(Isr::kRbe);

    if (why == Rra::Command) {
        regs_.clear_bits(SonicReg::Cr, Cr::kRrra);
    } else {
        const SonicWord rsc = regs_[SonicReg::Rsc].masked(SonicWord{0xFF00});
        regs_.set(SonicReg::Rsc, rsc.advanced(infra::ByteCount{0x100}));
    }
}

void SonicChip::load_cam_() noexcept {
    while (!regs_[SonicReg::Cdc].zero()) {
        Words<4> entry{};
        if (!read_words_(address_(SonicReg::Urra, SonicReg::Cdp), entry))
            return;
        cam_[SonicCamSlot::of(entry[0])] = station_of(entry[1], entry[2], entry[3]);
        regs_.set(SonicReg::Cdp, regs_[SonicReg::Cdp].advanced(words_(entry.size())));
        regs_.set(SonicReg::Cdc, regs_[SonicReg::Cdc].less_one());
    }
    Words<1> enable{};
    if (!read_words_(address_(SonicReg::Urra, SonicReg::Cdp), enable))
        return;
    regs_.set(SonicReg::Ce, enable[0]);
    regs_.clear_bits(SonicReg::Cr, Cr::kLcam);
    raise_(Isr::kLcd);
}

infra::ByteCount SonicChip::stride_() const noexcept {
    return infra::ByteCount{regs_[SonicReg::Dcr].intersects(Dcr::kDw) ? 4u : 2u};
}

}
