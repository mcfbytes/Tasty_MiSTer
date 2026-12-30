// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/prefetch_worker.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "infra/prelude.h"
#include "os/timespec.h"

namespace mister::svc::disc {

namespace {

constexpr infra::ParkTimeout kRunningPollMs{100};
constexpr infra::ParkTimeout kParkedPollMs = infra::kForever;
}

void PrefetchWorker::rest_(infra::ParkTimeout ms, HunkIndex want, bool watch_free) noexcept {
    rests_ = true;
    rest_parked_ = false;
    rest_ms_ = ms;
    want_seen_ = want;
    watch_free_ = watch_free;
}

void PrefetchWorker::record_parked_rest_() noexcept {
    rests_ = true;
    rest_parked_ = true;
    rest_ms_ = kParkedPollMs;
}

bool PrefetchWorker::idle() const noexcept {
    if (!rests_)
        return false;

    if (rest_parked_)
        return wires_.parked.load(std::memory_order_acquire)
            && media_.outbound() == 0
            && hunks_.outbound() == 0
            && !park_.pending();
    return !(
        media_.outbound() != 0
        || park_.pending()
        || wires_.want_hunk.load(std::memory_order_acquire) != want_seen_
        || (watch_free_ && hunks_.outbound() != 0)
    );
}

void PrefetchWorker::take_attaches_() noexcept {
    for (PrefetchWires::Media::Job job = media_.take(); job; job = media_.take()) {
        held_ = PrefetchWires::Hunks::Job{};
        ChdMedia& m = *job;
        src_ = std::move(m.src);
        geo_ = m.geo;
        forward_span_ = m.forward_span;
        next_ = HunkIndex{};
        tracking_ = HunkIndex::none();
        disabled_ = false;

        park_.answer_through(m.stamp);

        wires_.parked.store(false, std::memory_order_release);
        job.complete();
    }
}

void PrefetchWorker::return_lent_(std::size_t lent) noexcept {
    for (; lent != 0; --lent)
        (void)hunks_.take();
}

void PrefetchWorker::release_media_() noexcept {

    const std::size_t lent = hunks_.outbound();
    take_attaches_();
    held_ = PrefetchWires::Hunks::Job{};
    return_lent_(lent);
    src_.reset();
    tracking_ = HunkIndex::none();
    next_ = HunkIndex{};
    disabled_ = false;
}

void PrefetchWorker::serve() noexcept {
    TASTY_SEAT_BODY(PrefetchWorker);
    rests_ = false;
    const std::size_t lent = hunks_.outbound();
    take_attaches_();
    if (const auto taken = park_.take()) {

        release_media_();
        wires_.parked.store(true, std::memory_order_release);
        park_.done(*taken);
        record_parked_rest_();
        return;
    }
    if (wires_.parked.load(std::memory_order_acquire)) {
        return_lent_(lent);
        record_parked_rest_();
        return;
    }

    const HunkIndex want = wires_.want_hunk.load(std::memory_order_acquire);
    if (want != HunkIndex::none() && want != tracking_) {
        if (tracking_ == HunkIndex::none()) {

            tracking_ = want;
            next_ = want;
        } else if (want > next_ || (want < tracking_ && (tracking_ - want) > kPrefetchLookBehind)) {

            tracking_ = want;
            next_ = want;
            wires_.seeks.add();
        } else {

            tracking_ = want;
        }
    }

    const HunkCount lead = next_ - tracking_;
    const bool no_work = disabled_
        || (src_ == nullptr)
        || (want == HunkIndex::none())
        || !geo_.hunk_count.contains(next_)
        || (lead >= forward_span_);

    PrefetchWires::Hunks::Job job;
    if (!no_work) {
        if (held_) {
            job = std::move(held_);
        } else {
            job = hunks_.take();
        }
    }
    if (no_work || !job) {
        rest_(kRunningPollMs, want, !no_work);
        return;
    }

    const HunkIndex h = next_;
    const std::span<std::byte> dst = wires_.hunk_to_fill(
        job,
        xthread::SlotStride{geo_.hunk_extent()}
    );

    const std::chrono::steady_clock::time_point t0 = os::steady_now();
    auto r = src_->read_hunk(h, dst);
    const auto took = std::chrono::duration_cast<std::chrono::microseconds>(os::steady_now() - t0);
    wires_.decode_us.add(static_cast<std::uint32_t>(took.count()));
    if (!r) {
        wires_.errors.add();

        held_ = std::move(job);
        disabled_ = true;
        return;
    }
    wires_.decodes.add();
    job->hunk = h;
    job.complete();
    job = PrefetchWires::Hunks::Job{};
    next_ = next_ + kOneHunk;

    if (!sprinting_())
        rest_(kPrefetchTopUpMs, want, false);
}

void PrefetchWorker::release() noexcept {
    const auto t = park_.take();
    release_media_();
    wires_.parked.store(true, std::memory_order_release);
    if (t)
        park_.done(*t);
}

void PrefetchWorker::park_now() noexcept {
    TASTY_SEAT_BODY(PrefetchWorker);
    const auto t = park_.take();
    release_media_();
    wires_.parked.store(true, std::memory_order_release);
    if (t)
        park_.done(*t);
}

}
