// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <variant>

#include "infra/message_sum.h"
#include "infra/saturating.h"
#include "svc/config/setting_id.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_placement.h"

namespace mister::ui {

struct SettingQuery {

    struct ByGroup {
        SettingGroup group = SettingGroup::Hub;
        SettingTier tier = SettingTier::Everyday;
        std::optional<svc::SettingId> focus{};
        friend constexpr bool operator==(const ByGroup&, const ByGroup&) = default;
    };

    struct ListPage {
        std::uint8_t v = 0;

        template <class T>
        [[nodiscard]] constexpr std::span<const T> rows_of(std::span<const T> list) const noexcept;

        template <class T>
        [[nodiscard]] constexpr bool continues(std::span<const T> list) const noexcept;

        [[nodiscard]] constexpr ListPage next() const noexcept {
            return ListPage{infra::sat_inc(v)};
        }

        friend constexpr bool operator==(ListPage, ListPage) = default;
    };

    struct Alphabetical {
        ListPage page{};
        friend constexpr bool operator==(Alphabetical, Alphabetical) = default;
    };

    struct Unwired {
        ListPage page{};
        friend constexpr bool operator==(Unwired, Unwired) = default;
    };

    static constexpr std::size_t kListPageRows = 48;

    enum class Kind : std::uint8_t { ByGroup, Alphabetical, Unwired, kCount };
    using Arm = std::variant<ByGroup, Alphabetical, Unwired>;
    static_assert(
        std::variant_size_v<Arm> == infra::ordinal(Kind::kCount),
        "SettingQuery: one Kind per arm"
    );
    template <Kind K, class T>
    static constexpr bool
        kArmIs = std::is_same_v<std::variant_alternative_t<infra::ordinal(K), Arm>, T>;
    static_assert(
        kArmIs<Kind::ByGroup, ByGroup>
        && kArmIs<Kind::Alphabetical, Alphabetical>
        && kArmIs<Kind::Unwired, Unwired>
    );

    Arm arm{ByGroup{}};
    friend constexpr bool operator==(const SettingQuery&, const SettingQuery&) = default;
};

template <class T>
constexpr std::span<const T> SettingQuery::ListPage::rows_of(
    std::span<const T> list
) const noexcept {
    const std::span<const T> rest = list.subspan(
        std::min(list.size(), std::size_t{v} * kListPageRows)
    );
    return rest.first(std::min(rest.size(), kListPageRows));
}

template <class T>
constexpr bool SettingQuery::ListPage::continues(std::span<const T> list) const noexcept {
    return !next().rows_of(list).empty();
}

}
