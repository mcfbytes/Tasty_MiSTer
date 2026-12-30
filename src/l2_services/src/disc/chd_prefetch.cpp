// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/chd_prefetch.h"

#include <atomic>
#include <cstdint>
#include <optional>
#include <utility>

#include "infra/prelude.h"

namespace mister::svc::disc {

void ChdPrefetch::reset_consumer_() noexcept {

    for (std::size_t i = 0; i < resident_count_; ++i)
        resident_[i] = PrefetchWires::Hunks::Loan{};
    resident_count_ = 0;

    while (const PrefetchWires::Hunks::Loan home = hunks_.reap()) {
    }
    want_ = HunkIndex::none();
}

bool ChdPrefetch::all_home_() const noexcept {
    const PrefetchWires::Hunks::Census c = hunks_.census();
    return c.idle == c.live;
}

void ChdPrefetch::give_back_(PrefetchWires::Hunks::Loan hand) noexcept {
    if (wires_.latch.asked() != lent_under_)
        return;
    if (wires_.parked.load(std::memory_order_acquire))
        return;
    hunks_.send(std::move(hand));
}

bool ChdPrefetch::owner_sees_parked_() noexcept {
    reap_handovers_();
    return !handover_out_ && wires_.parked.load(std::memory_order_acquire);
}

void ChdPrefetch::reap_handovers_() noexcept {

    while (PrefetchWires::Media::Loan back = media_.reap())
        handover_out_ = false;
}

bool ChdPrefetch::settle_park() noexcept {

    if (!wires_.opened())
        return true;
    if (!owner_sees_parked_()) {

        poisoned_ = true;
        return false;
    }
    reset_consumer_();

    poisoned_ = !all_home_();
    return !poisoned_;
}

Ex<void> ChdPrefetch::attach(std::unique_ptr<IChdSource> src, ChdGeometry geo) noexcept {

    if (!wires_.opened())
        return std::unexpected(Error{Errc::io, ERR_SITE(), 0});

    if (!owner_sees_parked_())
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    if (!src || geo.hunk_extent() == 0 || geo.hunk_count == HunkCount{}) {
        return std::unexpected(geo.hunk_bytes.refusal(Errc::bad_format, ERR_SITE()));
    }

    depth_ = HunkCount{};
    hunk_extent_ = 0;
    poisoned_ = false;

    const std::optional<HunkCount> depth = derive_depth(kPrefetchBudgetBytes, geo.hunk_bytes);
    if (!depth) {
        return std::unexpected(geo.hunk_bytes.refusal(Errc::bad_format, ERR_SITE()));
    }

    if (geo.extent_of(*depth) > kPrefetchBudgetBytes) {
        return std::unexpected(geo.hunk_bytes.refusal(Errc::bad_format, ERR_SITE()));
    }

    reset_consumer_();
    wires_.want_hunk.store(HunkIndex::none(), std::memory_order_release);

    hunk_extent_ = geo.hunk_extent();
    depth_ = *depth;

    const HunkCount avail = depth_ - kPrefetchLookBehind;
    ChdMedia media;
    media.src = std::move(src);
    media.geo = geo;
    media.forward_span = avail < kPrefetchForwardSpan ? avail : kPrefetchForwardSpan;

    lent_under_ = wires_.latch.asked();
    media.stamp = lent_under_;

    if (!hunks_.set_live(static_cast<std::uint8_t>(depth_.v))) {
        depth_ = HunkCount{};
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }

    if (auto r = hand_over_(std::move(media)); !r) {
        depth_ = HunkCount{};
        return r;
    }

    for (HunkCount seeded{}; seeded < depth_; seeded += kOneHunk)
        hunks_.send(hunks_.acquire());

    wires_.wake.flag().kick();
    return {};
}

Ex<void> ChdPrefetch::hand_over_(ChdMedia&& media) noexcept {
    reap_handovers_();
    PrefetchWires::Media::Loan loan = media_.acquire();
    if (!loan)
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    *loan = std::move(media);
    const std::uint32_t refused = wires_.media.breaches();
    media_.send(std::move(loan));

    if (wires_.media.breaches() != refused)
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    handover_out_ = true;
    return {};
}

std::size_t ChdPrefetch::evict_(HunkIndex current) noexcept {

    const HunkCount behind = current - HunkIndex{};
    const HunkCount look = behind < kPrefetchLookBehind ? behind : kPrefetchLookBehind;
    const HunkIndex lo = current - look;
    std::size_t w = 0;
    std::size_t released = 0;
    for (std::size_t i = 0; i < resident_count_; ++i) {
        const HunkIndex h = resident_hunk_[i];
        const bool in_window = h >= lo && (h - lo) < depth_;
        if (!in_window) {
            give_back_(std::move(resident_[i]));
            ++released;
            continue;
        }
        resident_hunk_[w] = resident_hunk_[i];
        resident_[w++] = std::move(resident_[i]);
    }
    resident_count_ = w;
    if (released != 0)
        wires_.evictions.add(static_cast<std::uint32_t>(released));
    return released;
}

std::span<const std::byte> ChdPrefetch::take(HunkIndex hunk) noexcept {
    if (!attached() || poisoned_)
        return {};

    bool kicked = false;
    if (hunk != want_) {
        want_ = hunk;
        wires_.want_hunk.store(hunk, std::memory_order_release);
        wires_.wake.flag().kick_if_armed();
        kicked = true;
    }

    for (;;) {
        auto l = hunks_.reap();
        if (!l)
            break;

        if (!l.completed())
            continue;
        if (HunkCount::of_slots(resident_count_) >= depth_) {
            give_back_(std::move(l));
            continue;
        }
        resident_hunk_[resident_count_] = l->hunk.value_or(HunkIndex::none());
        resident_[resident_count_++] = std::move(l);
    }

    if (evict_(hunk) != 0 && !kicked)
        wires_.wake.flag().kick_if_armed();

    for (std::size_t i = 0; i < resident_count_; ++i) {
        if (resident_hunk_[i] == hunk) {
            wires_.hits.add();
            return wires_.hunk_to_read(resident_[i], xthread::SlotStride{hunk_extent_});
        }
    }
    return {};
}

}
