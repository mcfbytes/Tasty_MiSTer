// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/board_windows.h"

#include <cstddef>
#include <cstdio>
#include <utility>

#include "hal/reg_block.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"

namespace mister::hal {

Ex<BoardWindows> BoardWindows::open(const BoardProfile& profile, FallbackNotice notice) {
    if (!windows_well_formed(profile.windows)) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    BoardWindows w{profile};
    for (const WindowDecl& d : profile.windows) {
        if (d.id == profile.lw_window)
            continue;
        auto m = detail::map_named(d.uio_name, d.region.phys, d.region.len);
        if (!m)
            return std::unexpected(m.error());

        if (!m->via_uio && notice == FallbackNotice::Announce) {
            std::fprintf(
                stderr,
                "mister: window \"%s\" (0x%08llx) mapped via /dev/mem — no UIO node "
                "named \"%s\"\n",
                d.region.name.data(),
                static_cast<unsigned long long>(d.region.phys.v),
                d.uio_name.data()
            );
        }
        const auto slot = static_cast<std::size_t>(d.id);
        const detail::MappedRegs& page = w.pages_[slot].emplace(std::move(*m));
        if (auto b = w.bind_slot(d.id, reg::Block::lend_of(page.pages, os::MapLength{page.lead}));
            !b) {
            return std::unexpected(b.error());
        }
    }
    return w;
}

Ex<BoardWindows> BoardWindows::attach(
    const BoardProfile& profile,
    std::span<const WindowImage> images
) {
    if (!windows_well_formed(profile.windows)) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    BoardWindows w{profile};
    for (const WindowImage& img : images) {
        const std::size_t slot = infra::ordinal(img.id);
        if (slot >= profile.windows.size()) {
            return std::unexpected(
                Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(slot)}
            );
        }

        if (auto b = w.bind_slot(
                img.id,
                reg::Lend::over(img.words).first(profile.windows[slot].region.len)
            );
            !b) {
            return std::unexpected(b.error());
        }
    }
    return w;
}

Ex<void> BoardWindows::bind_slot(WindowId id, reg::Lend lend) {
    const std::size_t slot = infra::ordinal(id);
    if (slot >= profile_->windows.size()
        || id == profile_->lw_window
        || !lend.lent()
        || lends_[slot].lent()) {
        return std::unexpected(
            Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(slot)}
        );
    }
    lends_[slot] = lend;
    return {};
}

Ex<reg::Block> BoardWindows::lead_of(WindowId id, std::size_t need) const {
    const std::size_t slot = infra::ordinal(id);
    if (slot >= profile_->windows.size() || !lends_[slot].lent()) {
        return std::unexpected(
            Error{Errc::dt_missing, ERR_SITE(), static_cast<std::uint32_t>(slot)}
        );
    }
    if (need == 0 || lends_[slot].size() < need) {
        return std::unexpected(
            Error{Errc::slot_range, ERR_SITE(), static_cast<std::uint32_t>(need)}
        );
    }

    return reg::Block::redeem(lends_[slot]);
}

Ex<GpoGpiPair> BoardWindows::take_gpo_gpi() {
    auto gpo = pair_gpo();
    if (!gpo)
        return std::unexpected(gpo.error());
    auto gpi = pair_gpi();
    if (!gpi)
        return std::unexpected(gpi.error());
    const auto timing = LinkTimingValues::resolve(profile_->timing, ERR_SITE());
    if (!timing)
        return std::unexpected(timing.error());
    auto claim = pair_claims_->claim(GpoGpiPairId::Link);
    if (!claim)
        return std::unexpected(claim.error());
    return GpoGpiPair{GpoGpiRegs{*gpo, *gpi}, *timing, std::move(*claim)};
}

template <class Layout>
Ex<BlockView<Layout>> BoardWindows::pair_reg(FactField field) const {
    const auto* pair = std::get_if<PairInWindow>(&profile_->pair);
    if (pair == nullptr)
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    const Fact<std::uint32_t>& offset = field == FactField::GpoOffset ? pair->gpo : pair->gpi;
    const auto fact = offset.resolve(ERR_SITE(), static_cast<std::uint32_t>(field));
    if (!fact)
        return std::unexpected(fact.error());
    const std::uint32_t off = *fact;
    auto base = lead_of(pair->window, static_cast<std::size_t>(off) + Layout::kSize);
    if (!base)
        return std::unexpected(base.error());
    auto r = base->template view<Layout>(off);
    if (!r)
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), off});
    return *r;
}

Ex<BlockView<GpoBlock>> BoardWindows::pair_gpo() const {
    return pair_reg<GpoBlock>(FactField::GpoOffset);
}

Ex<BlockView<GpiBlock>> BoardWindows::pair_gpi() const {
    return pair_reg<GpiBlock>(FactField::GpiOffset);
}

}
