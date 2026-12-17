// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/core_frame_record.h"
#include "app/capture/frame_stamp.h"
#include "app/types.h"
#include "hal/types.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"

namespace mister::app::capture {

class FrameNumbering {
    TASTY_SEAT_EXEMPT(component);

public:
    struct LastCtr {
        hal::HeaderCtr ctr{};
        os::RawMonotonicClock::time_point seen{};
    };

    static constexpr std::size_t kAnchorWindow = 8;

    enum class SampleTiming : std::uint8_t {
        AfterPush,
        BeforePush,
    };

    struct Gap {
        CoreFrameCount frames{};
        bool estimated = false;
    };

    struct Stamped {
        FrameStamp stamp{};
        bool rebased = false;
        bool drifted = false;
    };

    void restart() noexcept;

    [[nodiscard]] const std::optional<LastCtr>& last() const noexcept { return last_; }

    [[nodiscard]] WideCoreFrame core_frame() const noexcept { return current_(); }

    [[nodiscard]] std::int64_t period() const noexcept { return period_ns_; }

    [[nodiscard]] Gap frames_since(
        hal::HeaderCtr ctr,
        os::RawMonotonicClock::time_point now,
        infra::OptRef<const CoreFrameRecord> cell,
        CoreFrameGap lag,
        CoreFrameGap behind,
        bool woven,
        bool anchored
    ) noexcept;

    void advance(CoreFrameCount n) noexcept { ext_ += CoreFrameGap::of_count(n); }

    [[nodiscard]] bool anchor(
        const CoreFrameRecord& cell,
        CoreFrameGap lag,
        SampleTiming timing,
        bool vote,
        bool anchored
    ) noexcept;

    [[nodiscard]] Stamped stamp(
        hal::HeaderCtr ctr,
        os::RawMonotonicClock::time_point now,
        infra::OptRef<const CoreFrameRecord> cell,
        const std::optional<CoreFrameRecord>& last_cell,
        bool anchored,
        CoreFrameGap lag
    ) noexcept;
    [[nodiscard]] MoviePosition movie_of(
        const CoreFrameRecord& cell,
        WideCoreFrame core
    ) const noexcept;

private:
    static constexpr CoreFrameGap kBeforeFirstCopy{-1};

    static constexpr std::int64_t kDefaultPeriodNs = 16'666'667;

    [[nodiscard]] WideCoreFrame current_() const noexcept { return ext_ + anchor_off_; }

    void rebase_(const CoreFrameRecord& cell, WideCoreFrame core, CoreFrameGap lag) noexcept;

    [[nodiscard]] CoreFrameGap window_largest_() const noexcept;

    [[nodiscard]] CoreFrameGap window_majority_() const noexcept;
    [[nodiscard]] bool cross_check_(
        const CoreFrameRecord& cell,
        WideCoreFrame core,
        CoreFrameGap lag
    ) const noexcept;

    std::optional<LastCtr> last_{};
    WideCoreFrame ext_{};
    CoreFrameGap anchor_off_ = kBeforeFirstCopy;

    std::int64_t period_ns_ = kDefaultPeriodNs;
    std::array<CoreFrameGap, kAnchorWindow> window_{};
    std::uint8_t nwindow_ = 0;
    std::uint8_t window_next_ = 0;

    SampleTiming window_timing_ = SampleTiming::AfterPush;

    CoreFrameGap cell_off_{};
    CoreFrameEpoch cell_epoch_{};
};

}
