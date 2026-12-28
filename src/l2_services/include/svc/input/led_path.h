// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

#include "infra/decimal_text.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::svc::input {

struct LedLevel {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr LedLevel lit(bool on) noexcept {
        return LedLevel{static_cast<std::uint8_t>(on ? 1 : 0)};
    }

    [[nodiscard]] static constexpr LedLevel brightest() noexcept {
        return LedLevel{std::numeric_limits<std::uint8_t>::max()};
    }

    [[nodiscard]] constexpr std::optional<LedLevel> next() const noexcept {
        if (*this == brightest())
            return std::nullopt;
        return LedLevel{static_cast<std::uint8_t>(v + 1u)};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(LedLevel, LedLevel) = default;
};

class LedPath {
    TASTY_SEAT_EXEMPT(component);

public:
    struct Device {
        std::string_view sys_root{};
        std::string_view sysfs{};
    };

    struct Attribute {
        std::string_view led{};
        std::string_view file{};
    };

    [[nodiscard]] static std::optional<LedPath> of(const Device& device) noexcept;

    [[nodiscard]] std::optional<LedPath> beside(std::string_view stem) const noexcept;

    [[nodiscard]] const infra::PathText& directory() const noexcept { return directory_; }

    bool set(std::string_view led, LedLevel level) const noexcept;
    bool put(const Attribute& attribute, std::string_view text) const noexcept;

    [[nodiscard]] std::optional<LedLevel> get(std::string_view led) const noexcept;

private:
    [[nodiscard]] std::optional<infra::PathText> path_of_(
        const Attribute& attribute
    ) const noexcept;

    infra::PathText directory_{};
    infra::PathText base_{};
};

}
