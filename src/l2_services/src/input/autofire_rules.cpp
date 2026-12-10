// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/autofire_rules.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string_view>

#include "infra/ascii.h"
#include "infra/indexed_array.h"
#include "svc/config_snapshot.h"

namespace mister::svc::input {

namespace {

constexpr std::size_t kReadChars = 255;
constexpr float kMaxHz = 30.0F;
constexpr CycleFrames kShortestHzCycle{2};
constexpr char kTokenSeparator = ',';
constexpr std::array<std::string_view, 2> kLiteralPrefixes{"0b", "0B"};
constexpr std::string_view kOffLabel = "disabled";
constexpr std::string_view kLiteralLabel = "custom";

struct NamedPattern {
    std::string_view name;
    AutofirePattern pattern;
    CycleFrames frames;
};

constexpr std::array kNamedPatterns{
    NamedPattern{"GUNFRONTIER", AutofirePattern{0b000001111}, CycleFrames{9}},
    NamedPattern{"GAREGGA", AutofirePattern{0b0000111}, CycleFrames{7}},
};

using RateLabel = decltype(AutofireRate::label);

RateLabel label_of(std::string_view base, CycleFrames frames) noexcept {
    std::array<char, kRateLabelChars + 1> text{};
    const double hz = static_cast<double>(frames.hz());
    if (base.empty()) {
        (void)std::snprintf(text.data(), text.size(), "%.1fhz", hz);
    } else {
        (void)std::snprintf(
            text.data(),
            text.size(),
            "%.*s (%.1fhz)",
            static_cast<int>(base.size()),
            base.data(),
            hz
        );
    }
    RateLabel out{};
    (void)out.assign(std::string_view{text.data()});
    return out;
}

AutofireRate rate_of(AutofirePattern pattern, CycleFrames frames, std::string_view base) noexcept {
    return AutofireRate{.pattern = pattern, .frames = frames, .label = label_of(base, frames)};
}

AutofireRate rate_of_hz(float hz) noexcept {
    const CycleFrames cycle = CycleFrames::of_hz(hz);
    return rate_of(cycle.first_half(), cycle, {});
}

std::optional<AutofireRate> rate_of_literal(std::string_view token) noexcept {
    std::string_view digits{};
    for (const std::string_view prefix : kLiteralPrefixes) {
        if (token.starts_with(prefix))
            digits = token.substr(prefix.size());
    }
    const std::optional<CycleFrames> cycle = CycleFrames::of_digits(digits);
    if (!cycle)
        return std::nullopt;
    std::uint64_t mask = 0;
    for (const char c : digits) {
        if (c != '0' && c != '1')
            return std::nullopt;
        mask = (mask << 1u) | (c == '1' ? 1u : 0u);
    }
    return rate_of(AutofirePattern{mask}, *cycle, kLiteralLabel);
}

std::optional<AutofireRate> rate_of_number(std::string_view token) noexcept {
    std::array<char, kReadChars + 1> text{};
    const std::size_t n = token.size() < kReadChars ? token.size() : kReadChars;
    std::memcpy(text.data(), token.data(), n);
    char* end = nullptr;
    const float hz = std::strtof(text.data(), &end);
    if (end == text.data() || *end != '\0' || !(hz > 0.0F && hz <= kMaxHz))
        return std::nullopt;
    return rate_of_hz(hz);
}

std::optional<AutofireRate> rate_of_token(std::string_view token) noexcept {
    for (const NamedPattern& named : kNamedPatterns) {
        if (infra::ieq(token, named.name))
            return rate_of(named.pattern, named.frames, named.name);
    }
    if (std::optional<AutofireRate> literal = rate_of_literal(token))
        return literal;
    return rate_of_number(token);
}

AutofireRate off_rate() noexcept {
    AutofireRate off{};
    (void)off.label.assign(kOffLabel);
    return off;
}

template <std::size_t N>
std::string_view cfg_text(const char (&field)[N]) noexcept {
    return std::string_view{field, ::strnlen(field, N)};
}

}

CycleFrames CycleFrames::of_hz(float hz) noexcept {
    const double frames = std::ceil(static_cast<double>(kRateFrameHz) / static_cast<double>(hz));
    if (frames > kLongest.v)
        return kLongest;
    if (frames < kShortestHzCycle.v)
        return kShortestHzCycle;
    return CycleFrames{static_cast<std::uint8_t>(frames)};
}

bool AutofireRate::fires_on(HeldFrames held) const noexcept {
    return pattern.presses(frames.phase_of(held));
}

const AutofireRate& AutofireRates::at(AutofireRateIndex i) const noexcept {
    if (!i.within(count))
        return rows.front();
    return infra::at_index(rows, i);
}

AutofireRateIndex AutofireRates::next(AutofireRateIndex i) const noexcept {
    return i.next(count);
}

AutofireRates AutofireRates::parse(std::string_view text) noexcept {
    AutofireRates out{};
    out.rows.front() = off_rate();
    std::string_view rest = text.substr(0, kReadChars);
    constexpr AutofireRateCount kOneRow{1};
    constexpr AutofireRateCount kTableRows{kAutofireRates};
    while (!rest.empty() && out.count < kTableRows) {
        const std::size_t cut = rest.find(kTokenSeparator);
        const std::string_view token = rest.substr(0, cut);
        rest = cut == std::string_view::npos ? std::string_view{} : rest.substr(cut + 1);
        if (token.empty())
            continue;
        if (std::optional<AutofireRate> rate = rate_of_token(token)) {
            infra::at_index(out.rows, infra::affine::end_of<AutofireRateIndex>(out.count)) = *rate;
            out.count += kOneRow;
        }
    }
    if (out.count <= kOneRow && text != kDefaultAutofireRates)
        return parse(kDefaultAutofireRates);
    return out;
}

AutofireRules parse_autofire_rules(const ConfigValues& v) noexcept {
    AutofireRules out{};
    out.disabled = v.disable_autofire != 0;
    out.rates = AutofireRates::parse(cfg_text(v.autofire_rates));
    out.on_directions = v.autofire_on_directions != 0;
    return out;
}

}
