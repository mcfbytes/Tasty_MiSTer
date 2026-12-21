// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace mister::infra {

namespace detail {
template <class E>
    requires std::is_enum_v<E>
[[nodiscard]] consteval std::size_t row_ordinal(E e) {
    return static_cast<std::size_t>(e);
}
}

template <std::size_t Count, class Row, class K, std::size_t N>
    requires std::is_enum_v<K>
[[nodiscard]] consteval bool rows_are_ordinal(const std::array<Row, N>& rows, K Row::* key) {
    if (N != Count)
        return false;
    for (std::size_t i = 0; i < N; ++i)
        if (detail::row_ordinal(rows[i].*key) != i)
            return false;
    return true;
}

template <std::size_t Count, class Row, class K, std::size_t N>
    requires std::is_enum_v<K>
[[nodiscard]] consteval bool rows_are_ordinal(const std::array<const Row*, N>& rows, K Row::* key) {
    if (N != Count)
        return false;
    for (std::size_t i = 0; i < N; ++i)
        if (rows[i] == nullptr || detail::row_ordinal(rows[i]->*key) != i)
            return false;
    return true;
}

template <class Row, class K, std::size_t N>
    requires std::is_enum_v<K>
[[nodiscard]] consteval bool rows_are_ordinal(const std::array<Row, N>& rows, K Row::* key) {
    return rows_are_ordinal<detail::row_ordinal(std::remove_cv_t<K>::kCount)>(rows, key);
}

template <class Row, std::size_t N>
[[nodiscard]] consteval bool rows_are_ordinal(const std::array<Row, N>& rows) {
    using K = std::remove_cvref_t<decltype(rows[0].kind)>;
    if (N != detail::row_ordinal(K::kCount))
        return false;
    for (std::size_t i = 0; i < N; ++i)
        if (detail::row_ordinal(rows[i].kind) != i)
            return false;
    return true;
}

template <class Row, class T, std::size_t N>
[[nodiscard]] consteval std::array<T, N> column(const std::array<Row, N>& rows, T Row::* col) {
    std::array<T, N> out{};
    for (std::size_t i = 0; i < N; ++i)
        out[i] = rows[i].*col;
    return out;
}

namespace detail {
enum class OrdinalRowsProbe : unsigned char { A, B, kCount };
using OrdinalRowsProbeRow = std::pair<OrdinalRowsProbe, OrdinalRowsProbe>;
inline constexpr std::array<OrdinalRowsProbeRow, 2> kOrdinalRowsProbe{{
    {OrdinalRowsProbe::A, OrdinalRowsProbe::B},
    {OrdinalRowsProbe::B, OrdinalRowsProbe::A},
}};
}

static_assert(rows_are_ordinal(detail::kOrdinalRowsProbe, &detail::OrdinalRowsProbeRow::first));
static_assert(!rows_are_ordinal(detail::kOrdinalRowsProbe, &detail::OrdinalRowsProbeRow::second));

}
