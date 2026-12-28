// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/load_request.h"
#include "infra/seat.h"
#include "proto/link_op.h"
#include "proto/rtc_image.h"
#include "proto/types.h"

namespace mister::app {

class SessionUpOrder {
public:
    TASTY_SEAT_EXEMPT(const_shared);

    enum class Reset : std::uint8_t { Release, Hold };

    constexpr explicit SessionUpOrder(const proto::LinkOp::SessionUp& op) noexcept
        : rtc_(op.rtc),
          reset_(Reset::Release) {}

    constexpr explicit SessionUpOrder(const proto::LinkOp::SessionUpHeld& op) noexcept
        : rtc_(op.rtc),
          reset_(Reset::Hold) {}

    [[nodiscard]] constexpr const proto::RtcImage& rtc() const noexcept { return rtc_; }

    [[nodiscard]] constexpr bool holds_reset() const noexcept { return reset_ == Reset::Hold; }

private:
    proto::RtcImage rtc_;
    Reset reset_;
};

class CoreLoading {
public:
    TASTY_SEAT_EXEMPT(component);

    enum class Phase : std::uint8_t { Off, Starting, Feeding };

    [[nodiscard]] static constexpr bool starting(Phase p) noexcept { return p == Phase::Starting; }

    [[nodiscard]] static constexpr bool loading(Phase p) noexcept { return p != Phase::Off; }

    [[nodiscard]] static constexpr CoreLoading fed(
        const SessionUpOrder&,
        proto::BindGeneration gen
    ) noexcept {
        CoreLoading c;
        c.gen_ = gen;
        c.phase_ = Phase::Feeding;
        return c;
    }

    constexpr void arm(const proto::LinkOp::ApplyCore& a) noexcept {
        gen_ = a.gen;
        phase_ = Phase::Starting;
    }

    constexpr void arm_at_boot() noexcept {
        gen_ = kBootGen;
        phase_ = Phase::Starting;
    }

    constexpr void feed(const SessionUpOrder&) noexcept {
        if (phase_ != Phase::Off)
            phase_ = Phase::Feeding;
    }

    [[nodiscard]] constexpr bool end(const proto::LinkOp::EndLoading& e) noexcept {
        if (phase_ != Phase::Feeding || e.gen != gen_)
            return false;
        phase_ = Phase::Off;
        return true;
    }

    [[nodiscard]] constexpr bool end_feed(const proto::LinkOp::AbortSwitch& a) noexcept {
        if (phase_ != Phase::Feeding || a.gen != gen_)
            return false;
        phase_ = Phase::Off;
        return true;
    }

    constexpr void end(const proto::LinkOp::AbortSwitch&) noexcept { phase_ = Phase::Off; }

    constexpr void end(const proto::LinkOp::RebootNow&) noexcept { phase_ = Phase::Off; }

    constexpr void end(const proto::LinkOp::DropCore&) noexcept { phase_ = Phase::Off; }

    [[nodiscard]] constexpr Phase phase() const noexcept { return phase_; }

    [[nodiscard]] constexpr bool starting() const noexcept { return starting(phase_); }

    [[nodiscard]] constexpr bool loading() const noexcept { return loading(phase_); }

    [[nodiscard]] constexpr proto::BindGeneration gen() const noexcept { return gen_; }

private:
    proto::BindGeneration gen_{};
    Phase phase_ = Phase::Off;
};

}
