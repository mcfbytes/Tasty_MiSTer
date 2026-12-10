// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/affine.h"
#include "infra/endian.h"
#include "svc/input/autofire_types.h"

namespace mister::svc::input {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;

struct AutofireRateIndex {
    std::uint8_t v = 0;
    using affine_count = AutofireRateCount;
    using affine_index = AutofireRateIndex;

    [[nodiscard]] constexpr bool is_off() const noexcept { return *this == AutofireRateIndex{}; }

    [[nodiscard]] constexpr bool within(AutofireRateCount count) const noexcept {
        return infra::affine::in_bounds(count, *this);
    }

    [[nodiscard]] constexpr AutofireRateIndex next(AutofireRateCount count) const noexcept {
        const AutofireRateIndex after = *this + AutofireRateCount{1};
        return after.within(count) ? after : AutofireRateIndex{};
    }

    [[nodiscard]] constexpr AutofireRateIndex prev(AutofireRateCount count) const noexcept {
        if (is_off() || !within(count)) {
            return count == AutofireRateCount{}
                ? AutofireRateIndex{}
                : infra::affine::end_of<AutofireRateIndex>(count) - AutofireRateCount{1};
        }
        return *this - AutofireRateCount{1};
    }

    [[nodiscard]] static constexpr std::optional<AutofireRateIndex> of_file_field(
        std::span<const std::byte, sizeof(std::uint32_t)> field
    ) noexcept {
        const auto word = infra::load_le<std::uint32_t>(field);
        const auto low = infra::load_le<std::uint8_t>(field.first<sizeof(std::uint8_t)>());
        if (word != low)
            return std::nullopt;
        return AutofireRateIndex{low};
    }

    constexpr void store_file_field(
        std::span<std::byte, sizeof(std::uint32_t)> field
    ) const noexcept {
        infra::store_le<std::uint32_t>(field, v);
    }

    friend constexpr bool operator==(AutofireRateIndex, AutofireRateIndex) = default;
};

}
