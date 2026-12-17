// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <functional>
#include <span>
#include <type_traits>
#include <utility>

#include "infra/opt_ref.h"

namespace mister::cores {

template <class Row, class Key>
[[nodiscard]] consteval bool keys_ascend(
    std::type_identity_t<std::span<const Row>> rows,
    Key Row::* key
) noexcept {
    return std::ranges::adjacent_find(rows, std::ranges::greater_equal{}, key) == rows.end();
}

template <class Row, class Key>
[[nodiscard]] constexpr infra::OptRef<const Row> key_row_of(
    std::type_identity_t<std::span<const Row>> rows,
    Key Row::* key,
    const std::type_identity_t<Key>& want
) noexcept {
    const auto at = std::ranges::lower_bound(rows, want, std::ranges::less{}, key);
    if (at == rows.end() || std::invoke(key, *at) != want)
        return {};
    return infra::OptRef<const Row>{*at};
}

namespace detail {
using KeyRowProbe = std::pair<int, int>;
inline constexpr std::array<KeyRowProbe, 3> kKeyRowProbe{{{1, 10}, {4, 40}, {9, 90}}};
inline constexpr std::array<KeyRowProbe, 2> kKeyRowTwice{{{4, 40}, {4, 41}}};
}

static_assert(
    keys_ascend(detail::kKeyRowProbe, &detail::KeyRowProbe::first)
    && !keys_ascend(detail::kKeyRowTwice, &detail::KeyRowProbe::first)
);
static_assert(
    key_row_of(detail::kKeyRowProbe, &detail::KeyRowProbe::first, 4)->second == 40
    && !key_row_of(detail::kKeyRowProbe, &detail::KeyRowProbe::first, 5)
    && !key_row_of(detail::kKeyRowProbe, &detail::KeyRowProbe::first, 10)
);

}
