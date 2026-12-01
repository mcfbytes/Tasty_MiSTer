// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_gated_pair_link.h"

#include <utility>

#include "hal/gpi_block.h"
#include "hal/gpo_block.h"

namespace mister::boards::agilex5 {

std::optional<GatedPairLink> GatedPairLink::over(
    const hal::BoardProfile& row,
    const hal::LinkTimingValues& timing,
    xthread::RtStats* stats
) noexcept {
    const auto pair = hal::posted_pair(row);
    if (!pair)
        return std::nullopt;
    return GatedPairLink{hal::GpoGpiPort::unbound(timing, stats), *pair};
}

GatedPairLink::GatedPairLink(hal::GpoGpiPort port, hal::PostedPair pair) noexcept
    : port_(std::move(port)),
      pair_(pair) {}

Ex<void> GatedPairLink::refuse_unless_live_() const noexcept {
    if (armed_)
        return {};
    if (overflow_)
        return std::unexpected(overflow_->refusal(Errc::link_absent, ERR_SITE()));
    return std::unexpected(Error{Errc::link_absent, ERR_SITE(), 0});
}

bool GatedPairLink::ready() const {
    TASTY_SEAT_BODY(GatedPairLink);
    return armed_ && port_.ready();
}

hal::LinkStanding GatedPairLink::standing() const noexcept {
    TASTY_SEAT_BODY(GatedPairLink);
    return armed_ ? hal::LinkStanding::Live : hal::LinkStanding::StandsBy;
}

void GatedPairLink::quiesce() noexcept {
    TASTY_SEAT_BODY(GatedPairLink);
    armed_ = false;
}

Ex<void> GatedPairLink::rearm(hal::ReachLend lend) {
    TASTY_SEAT_BODY(GatedPairLink);
    armed_ = false;
    const hal::reg::Block lease = hal::reg::Block::redeem(lend.view(pair_.reach()));
    const auto gpo = pair_.gpo.view_in<hal::GpoBlock>(lease);
    const auto gpi = pair_.gpi.view_in<hal::GpiBlock>(lease);
    const auto stat = pair_.stat.view_in<PairStatBlock>(lease);
    if (!gpo || !gpi || !stat)
        return std::unexpected(Error{Errc::link_absent, ERR_SITE(), 0});
    stat_ = *stat;
    overflow_.reset();
    static_cast<void>(port_.arm_over(*gpo, *gpi));
    armed_ = true;
    return {};
}

Ex<hal::CoreTypeByte> GatedPairLink::identify() {
    TASTY_SEAT_BODY(GatedPairLink);
    if (auto live = refuse_unless_live_(); !live)
        return std::unexpected(live.error());
    return port_.identify();
}

hal::CoreCapabilities GatedPairLink::latch_capabilities() {
    TASTY_SEAT_BODY(GatedPairLink);
    if (!armed_)
        return hal::CoreCapabilities{};
    return port_.latch_capabilities();
}

void GatedPairLink::set_core_reset(bool asserted) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (armed_)
        port_.set_core_reset(asserted);
}

void GatedPairLink::clear_signals() {
    TASTY_SEAT_BODY(GatedPairLink);
    if (armed_)
        port_.clear_signals();
}

void GatedPairLink::select(hal::ChipSelect cs) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (armed_)
        port_.select(cs);
}

void GatedPairLink::deselect() {
    TASTY_SEAT_BODY(GatedPairLink);
    if (!armed_)
        return;
    port_.deselect();
    const hal::RegWord stat = stat_.word(PairStatBlock::Reg::PairStat);
    if (!PairStatBlock::overflowed(stat))
        return;
    overflow_ = stat;
    armed_ = false;
}

Ex<hal::LinkWord> GatedPairLink::transfer(hal::LinkWord out) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (auto live = refuse_unless_live_(); !live)
        return std::unexpected(live.error());
    return port_.transfer(out);
}

hal::Width GatedPairLink::width() const noexcept {
    TASTY_SEAT_BODY(GatedPairLink);
    return armed_ ? port_.width() : hal::Width::Byte;
}

hal::IoVersion GatedPairLink::io_version() const noexcept {
    TASTY_SEAT_BODY(GatedPairLink);
    return armed_ ? port_.io_version() : hal::IoVersion{};
}

Ex<void> GatedPairLink::block_write(std::span<const std::uint8_t> data) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (auto live = refuse_unless_live_(); !live)
        return live;
    if (port_.width() == hal::Width::Word) {
        for (std::span<const std::uint8_t> rest = data; rest.size() >= 2u;
             rest = rest.subspan(2u)) {
            if (auto w = port_.transfer(hal::LinkWord::load_le(rest.first<2>())); !w)
                return std::unexpected(w.error());
        }
        return {};
    }
    for (const std::uint8_t byte : data) {
        if (auto w = port_.transfer(hal::LinkWord::of_byte(std::byte{byte})); !w)
            return std::unexpected(w.error());
    }
    return {};
}

Ex<void> GatedPairLink::block_read(std::span<std::uint8_t> data) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (auto live = refuse_unless_live_(); !live)
        return live;
    if (port_.width() == hal::Width::Word) {
        for (std::span<std::uint8_t> rest = data; rest.size() >= 2u; rest = rest.subspan(2u)) {
            const auto w = port_.transfer(hal::LinkWord{});
            if (!w)
                return std::unexpected(w.error());
            w->store_le(rest.first<2>());
        }
        return {};
    }
    for (std::span<std::uint8_t> rest = data; !rest.empty(); rest = rest.subspan(1u)) {
        const auto w = port_.transfer(hal::LinkWord{});
        if (!w)
            return std::unexpected(w.error());
        w->store_low(rest.first<1>());
    }
    return {};
}

Ex<void> GatedPairLink::post(hal::LinkWord out) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (auto live = refuse_unless_live_(); !live)
        return live;
    return port_.post(out);
}

Ex<bool> GatedPairLink::posted_done() {
    TASTY_SEAT_BODY(GatedPairLink);
    if (auto live = refuse_unless_live_(); !live)
        return std::unexpected(live.error());
    return port_.posted_done();
}

void GatedPairLink::abandon_post() noexcept {
    TASTY_SEAT_BODY(GatedPairLink);
    if (armed_)
        port_.abandon_post();
}

Ex<bool> GatedPairLink::transfer_or_post(hal::LinkWord out) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (auto live = refuse_unless_live_(); !live)
        return std::unexpected(live.error());
    return port_.transfer_or_post(out);
}

bool GatedPairLink::posted() const noexcept {
    TASTY_SEAT_BODY(GatedPairLink);
    return armed_ && port_.posted();
}

hal::PinSample GatedPairLink::sample() const noexcept {
    TASTY_SEAT_BODY(GatedPairLink);
    return armed_ ? port_.sample() : hal::PinSample{};
}

void GatedPairLink::ocram_run(hal::OcramRunEdge edge) {
    TASTY_SEAT_BODY(GatedPairLink);
    if (armed_)
        port_.ocram_run(edge);
}

}
