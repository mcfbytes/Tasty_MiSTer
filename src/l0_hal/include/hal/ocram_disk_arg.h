// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/ocram_lane_tag.h"
#include "hal/reg_field.h"

namespace mister::hal::ocram {

class RecordHeader;

class DiskArg {
    using Field = RegField<std::uint8_t>;

public:
    constexpr DiskArg() noexcept = default;

    [[nodiscard]] static constexpr DiskArg of(LaneTag tag) noexcept {
        return DiskArg{kTag.set(0, Field::Value{tag.v})};
    }

    [[nodiscard]] constexpr DiskArg as_last() const noexcept {
        return DiskArg{kLast.set(v, Field::Value{true})};
    }

    [[nodiscard]] constexpr LaneTag tag() const noexcept { return LaneTag{kTag.get(v)}; }

    [[nodiscard]] constexpr bool last() const noexcept { return kLast.test(v); }

    friend constexpr bool operator==(DiskArg, DiskArg) = default;

private:
    friend class RecordHeader;
    static constexpr Field kTag{0, 0xF};
    static constexpr Field kReserved{4, 0x7};
    static constexpr Field kLast{7, 1};

    constexpr explicit DiskArg(std::uint8_t arg) noexcept : v(arg) {}

    [[nodiscard]] constexpr RegField<std::uint32_t>::Value field() const noexcept {
        return RegField<std::uint32_t>::Value{v};
    }

    [[nodiscard]] static constexpr std::optional<DiskArg> of_field(std::uint32_t field) noexcept {
        const DiskArg arg{static_cast<std::uint8_t>(field)};
        if (kReserved.test(arg.v))
            return std::nullopt;
        return arg;
    }

    std::uint8_t v = 0;
};

static_assert(DiskArg::of(LaneTag::of(9).value()).as_last().tag() == LaneTag::of(9).value());

}
