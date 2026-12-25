// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "app/hd/hd_renderer_fault.h"
#include "infra/seat.h"

namespace mister::app::hd {

enum class HdAbsence : std::uint8_t {
    StyleOff,
    NoFramebuffer,
    DirectVideo,
    NoSink,
    NoMode,
    Tenant,
    DoesNotFit,
};

struct HdPresenceFacts {
    bool style_on = false;
    bool direct_video = false;
    bool sink_detached = false;
};

class HdPresence final {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    enum class Kind : std::uint8_t { Present, Pending, Absent, Faulted };

    constexpr HdPresence() noexcept = default;

    [[nodiscard]] static constexpr HdPresence present() noexcept {
        return HdPresence{Kind::Present, {}, {}};
    }

    [[nodiscard]] static constexpr HdPresence pending() noexcept {
        return HdPresence{Kind::Pending, {}, {}};
    }

    [[nodiscard]] static constexpr HdPresence absent(HdAbsence why) noexcept {
        return HdPresence{Kind::Absent, why, {}};
    }

    [[nodiscard]] static constexpr HdPresence faulted(HdRendererFault cause) noexcept {
        return HdPresence{Kind::Faulted, {}, cause};
    }

    [[nodiscard]] constexpr Kind kind() const noexcept { return kind_; }

    [[nodiscard]] constexpr bool is_present() const noexcept { return kind_ == Kind::Present; }

    [[nodiscard]] constexpr bool is_pending() const noexcept { return kind_ == Kind::Pending; }

    [[nodiscard]] constexpr bool is_absent() const noexcept { return kind_ == Kind::Absent; }

    [[nodiscard]] constexpr std::optional<HdAbsence> absence() const noexcept { return why_; }

    [[nodiscard]] constexpr bool awaits_display() const noexcept {
        return why_ == HdAbsence::NoSink || why_ == HdAbsence::NoMode;
    }

    [[nodiscard]] constexpr bool classic_stands_in() const noexcept {
        return is_absent() && why_ != HdAbsence::StyleOff && why_ != HdAbsence::Tenant;
    }

    [[nodiscard]] constexpr std::optional<HdRendererFault> fault() const noexcept { return cause_; }

    friend constexpr bool operator==(const HdPresence&, const HdPresence&) = default;

private:
    constexpr HdPresence(
        Kind kind,
        std::optional<HdAbsence> why,
        std::optional<HdRendererFault> cause
    ) noexcept
        : kind_(kind),
          why_(why),
          cause_(cause) {}

    Kind kind_ = Kind::Absent;
    std::optional<HdAbsence> why_{HdAbsence::NoFramebuffer};
    std::optional<HdRendererFault> cause_{};
};

inline constexpr std::chrono::seconds kHdReadyBound{5};

}
