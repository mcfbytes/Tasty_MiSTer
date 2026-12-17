// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/capture/frame_numbering.h"

#include <algorithm>
#include <chrono>
#include <limits>

#include "hal/types.h"

namespace mister::app::capture {

namespace {

constexpr std::int64_t kPeriodWeight = 7;
constexpr std::int64_t kPeriodSamples = kPeriodWeight + 1;

constexpr CoreFrameGap kWovenStep{2};

constexpr CoreFrameGap kOneFrame{1};

constexpr CoreFrameGap kCtrReach = CoreFrameGap::of_lead(hal::HeaderCtr::kReach);

constexpr CoreFrameGap kCtrTurn = kCtrReach + kOneFrame;

constexpr std::int64_t kHalfDivisor = 2;
constexpr CoreFrameGap kCtrHalfTurn = kCtrTurn / kHalfDivisor;

[[nodiscard]] constexpr CoreFrameGap unwrapped_near(CoreFrameGap lead, CoreFrameGap near) noexcept {
    return lead + std::max(CoreFrameGap{}, (near - lead + kCtrHalfTurn).truncated_to(kCtrTurn));
}

}

void FrameNumbering::restart() noexcept {
    last_.reset();
    ext_ = WideCoreFrame{};
    anchor_off_ = kBeforeFirstCopy;
    period_ns_ = kDefaultPeriodNs;
    cell_off_ = CoreFrameGap{};
    cell_epoch_ = CoreFrameEpoch{};
    nwindow_ = 0;
}

MoviePosition FrameNumbering::movie_of(
    const CoreFrameRecord& cell,
    WideCoreFrame core
) const noexcept {
    if (!cell.movie_frame.has_value())
        return kNoMovieFrame;
    const CoreFrameGap since_cell = core + cell_off_ - WideCoreFrame::numbered(cell.core_frame);
    const WideMovieFrame m = wide_frame(*cell.movie_frame) + since_cell.movie_span();
    constexpr WideMovieFrame kFloor{-std::numeric_limits<std::int32_t>::max()};
    return std::max(m, kFloor).narrowed();
}

bool FrameNumbering::anchor(
    const CoreFrameRecord& cell,
    CoreFrameGap lag,
    SampleTiming timing,
    bool vote,
    bool anchored
) noexcept {

    const CoreFrameGap off = WideCoreFrame::numbered(cell.core_frame) - lag - ext_;

    if (!anchored
        || cell.epoch != cell_epoch_
        || off - anchor_off_ > kOneFrame
        || timing != window_timing_)
        nwindow_ = window_next_ = 0;
    window_timing_ = timing;
    if (!vote && nwindow_ != 0)
        return false;
    window_[window_next_] = off;
    window_next_ = static_cast<std::uint8_t>((window_next_ + 1u) % kAnchorWindow);
    if (nwindow_ < kAnchorWindow)
        ++nwindow_;
    anchor_off_ = timing == SampleTiming::AfterPush ? window_largest_() : window_majority_();
    cell_off_ = CoreFrameGap{};
    cell_epoch_ = cell.epoch;
    return true;
}

CoreFrameGap FrameNumbering::window_largest_() const noexcept {
    return *std::max_element(window_.begin(), window_.begin() + nwindow_);
}

CoreFrameGap FrameNumbering::window_majority_() const noexcept {
    const auto first = window_.begin();
    const auto last = first + nwindow_;
    CoreFrameGap pick = *first;
    std::ptrdiff_t best = 0;
    for (auto v = first; v != last; ++v) {
        const std::ptrdiff_t n = std::count(first, last, *v);
        if (n > best || (n == best && *v < pick)) {
            best = n;
            pick = *v;
        }
    }
    return pick;
}

void FrameNumbering::rebase_(
    const CoreFrameRecord& cell,
    WideCoreFrame core,
    CoreFrameGap lag
) noexcept {

    cell_off_ = WideCoreFrame::numbered(cell.core_frame) - lag - core;
    cell_epoch_ = cell.epoch;
}

bool FrameNumbering::cross_check_(
    const CoreFrameRecord& cell,
    WideCoreFrame core,
    CoreFrameGap lag
) const noexcept {
    const WideCoreFrame by_cell = WideCoreFrame::numbered(cell.core_frame) - lag;
    const WideCoreFrame ours = core + cell_off_;
    return (by_cell - ours).beyond(kOneFrame);
}

FrameNumbering::Gap FrameNumbering::frames_since(
    hal::HeaderCtr ctr,
    os::RawMonotonicClock::time_point now,
    infra::OptRef<const CoreFrameRecord> cell,
    CoreFrameGap lag,
    CoreFrameGap behind,
    bool woven,
    bool anchored
) noexcept {
    if (!last_) {
        last_ = LastCtr{ctr, now};
        return {CoreFrameCount{1}, false};
    }
    const CoreFrameGap d = CoreFrameGap::of_lead(ctr.lead_over(last_->ctr));
    const std::int64_t dt = (now - last_->seen).count();
    CoreFrameGap n = d;
    bool estimated = false;
    const CoreFrameGap est{(dt + period_ns_ / 2) / period_ns_};
    if (est >= kCtrReach) {

        n = unwrapped_near(d, est);
        if (anchored && cell && cell->epoch == cell_epoch_) {
            const WideCoreFrame last = current_() + cell_off_;
            const CoreFrameGap by_cell = WideCoreFrame::numbered(cell->core_frame) - lag - last;

            if (by_cell + kOneFrame >= est)
                n = unwrapped_near(d, by_cell);
        }
        estimated = true;
        nwindow_ = window_next_ = 0;
    } else if (
        const CoreFrameGap step = woven ? kWovenStep : kOneFrame; d == step
        && behind == CoreFrameGap{}
        && dt > 0
        && std::chrono::nanoseconds{dt}
            < (step + kOneFrame).lasting_ns(std::chrono::nanoseconds{period_ns_})
    ) {

        period_ns_ = (kPeriodWeight * period_ns_ + step.period_ns_of(dt)) / kPeriodSamples;
    }
    last_ = LastCtr{ctr, now};
    return {n.core_frames(), estimated};
}

FrameNumbering::Stamped FrameNumbering::stamp(
    hal::HeaderCtr ctr,
    os::RawMonotonicClock::time_point now,
    infra::OptRef<const CoreFrameRecord> cell,
    const std::optional<CoreFrameRecord>& last_cell,
    bool anchored,
    CoreFrameGap lag
) noexcept {
    Stamped out{};
    FrameStamp& s = out.stamp;
    s.header_ctr = ctr;
    s.capture = now;
    const WideCoreFrame core = current_();
    s.core_frame = core;

    if (!cell && anchored && last_cell && last_cell->epoch == cell_epoch_)
        s.movie_frame = movie_of(*last_cell, core);
    if (!cell || !anchored)
        return out;
    if (cell->epoch != cell_epoch_) {
        rebase_(*cell, core, lag);
        out.rebased = true;
    }
    out.drifted = cross_check_(*cell, core, lag);
    s.movie_frame = movie_of(*cell, core);
    return out;
}

}
