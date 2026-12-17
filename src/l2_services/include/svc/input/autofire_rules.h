// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

#include "infra/affine.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "svc/input/autofire_types.h"
#include "svc/input/engine_types.h"

namespace mister::svc {
class ConfigSnapshot;
}

namespace mister::svc::input {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator+=;

inline constexpr std::size_t kAutofireRates = 32;

inline constexpr std::size_t kRateLabelChars = 31;

inline constexpr std::string_view kDefaultAutofireRates = "10,15,30";

inline constexpr float kRateFrameHz = 60.0F;

struct CycleFrames {
    std::uint8_t v = 0;
    static const CycleFrames kLongest;

    [[nodiscard]] constexpr HeldFrames length() const noexcept { return HeldFrames{v}; }

    [[nodiscard]] constexpr HeldFrames phase_of(HeldFrames held) const noexcept {
        return held.phase_in(length());
    }

    [[nodiscard]] static CycleFrames of_hz(float hz) noexcept;

    [[nodiscard]] static constexpr std::optional<CycleFrames> of_digits(
        std::string_view digits
    ) noexcept;

    [[nodiscard]] constexpr AutofirePattern first_half() const noexcept;

    [[nodiscard]] constexpr float hz() const noexcept {
        return v == 0 ? 0.0F : kRateFrameHz / static_cast<float>(v);
    }

    friend constexpr bool operator==(CycleFrames, CycleFrames) = default;
};

inline constexpr CycleFrames CycleFrames::kLongest{
    std::numeric_limits<decltype(AutofirePattern::v)>::digits
};

constexpr std::optional<CycleFrames> CycleFrames::of_digits(std::string_view digits) noexcept {
    if (digits.empty() || digits.size() > kLongest.v)
        return std::nullopt;
    return CycleFrames{static_cast<std::uint8_t>(digits.size())};
}

constexpr AutofirePattern CycleFrames::first_half() const noexcept {
    constexpr unsigned kHalves = 2;
    return AutofirePattern{(std::uint64_t{1} << (v / kHalves)) - 1u};
}

struct AutofireRate {
    AutofirePattern pattern{1};
    CycleFrames frames{1};
    FixedStr<kRateLabelChars + 1, StrFit::Clip> label{};

    [[nodiscard]] bool fires_on(HeldFrames held) const noexcept;
    friend constexpr bool operator==(const AutofireRate&, const AutofireRate&) = default;
};

struct AutofireRates {
    std::array<AutofireRate, kAutofireRates> rows{};
    AutofireRateCount count{1};

    [[nodiscard]] const AutofireRate& at(AutofireRateIndex i) const noexcept;

    [[nodiscard]] AutofireRateIndex next(AutofireRateIndex i) const noexcept;

    [[nodiscard]] std::span<const AutofireRate> listed() const noexcept {
        return infra::affine::first(std::span<const AutofireRate>{rows}, count);
    }

    [[nodiscard]] static AutofireRates parse(std::string_view text) noexcept;
    friend constexpr bool operator==(const AutofireRates&, const AutofireRates&) = default;
};

struct AutofireRules {
    bool disabled = false;
    AutofireRates rates{};
    bool on_directions = false;
    friend constexpr bool operator==(const AutofireRules&, const AutofireRules&) = default;
};

[[nodiscard]] AutofireRules parse_autofire_rules(const ConfigSnapshot& cfg) noexcept;

}
