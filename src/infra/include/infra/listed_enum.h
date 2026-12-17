// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>

namespace mister::infra {

template <class Raw, std::ranges::input_range List, class Proj = std::identity>
    requires std::is_enum_v<std::remove_cvref_t<
        std::invoke_result_t<Proj&, std::ranges::range_reference_t<const List&>>>>
[[nodiscard]] constexpr auto listed_enum_of(const List& list, Raw raw, Proj proj = {}) noexcept
    -> std::optional<std::remove_cvref_t<
        std::invoke_result_t<Proj&, std::ranges::range_reference_t<const List&>>>> {
    for (const auto& row : list) {
        const auto e = std::invoke(proj, row);
        if (Raw{std::to_underlying(e)} == raw)
            return e;
    }
    return std::nullopt;
}

namespace detail {
enum class ListedEnumProbe : std::uint8_t { A = 0x12, B = 0x43 };
inline constexpr std::array kListedEnumProbe{ListedEnumProbe::A, ListedEnumProbe::B};
}

static_assert(
    listed_enum_of(detail::kListedEnumProbe, std::uint8_t{0x43}) == detail::ListedEnumProbe::B
    && !listed_enum_of(detail::kListedEnumProbe, std::uint8_t{0x44})
);

}
