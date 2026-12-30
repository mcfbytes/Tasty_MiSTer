// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

namespace mister::hal::ocram {

class LaneTag {
public:
    static constexpr std::uint8_t kCount = 16;

    constexpr LaneTag() noexcept = default;

    [[nodiscard]] static constexpr std::optional<LaneTag> of(std::uint8_t tag) noexcept {
        if (tag >= kCount)
            return std::nullopt;
        return LaneTag{tag};
    }

    friend constexpr bool operator==(LaneTag, LaneTag) = default;

private:
    friend class DiskArg;

    constexpr explicit LaneTag(std::uint8_t tag) noexcept : v(tag) {}

    std::uint8_t v = 0;
};

static_assert(!LaneTag::of(16).has_value(), "the fabric's count is four bits");

}
