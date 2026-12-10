// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <variant>

#include "infra/fixed_str.h"
#include "infra/message_sum.h"
#include "infra/saturating.h"
#include "infra/span_cut.h"
#include "svc/config/setting_id.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_placement.h"
#include "ui/types.h"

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

    struct CoreOverrides {
        ListPage page{};
        friend constexpr bool operator==(CoreOverrides, CoreOverrides) = default;
    };

    struct OverridePick {
        ListPage page{};
        friend constexpr bool operator==(OverridePick, OverridePick) = default;
    };

    struct Matching {
        static constexpr std::size_t kTextMax = 32;
        FixedStr<kTextMax, StrFit::Clip> text{};
        ListPage page{};
        friend constexpr bool operator==(const Matching&, const Matching&) = default;
    };

    struct Changed {
        ListPage page{};
        friend constexpr bool operator==(Changed, Changed) = default;
    };

    static constexpr RowCount kListPageRows{48};

    enum class Kind : std::uint8_t {
        ByGroup,
        Alphabetical,
        Unwired,
        CoreOverrides,
        OverridePick,
        Matching,
        Changed,
        kCount
    };
    using Arm = std::
        variant<ByGroup, Alphabetical, Unwired, CoreOverrides, OverridePick, Matching, Changed>;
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
        && kArmIs<Kind::CoreOverrides, CoreOverrides>
        && kArmIs<Kind::OverridePick, OverridePick>
        && kArmIs<Kind::Matching, Matching>
        && kArmIs<Kind::Changed, Changed>
    );

    Arm arm{ByGroup{}};
    friend constexpr bool operator==(const SettingQuery&, const SettingQuery&) = default;
};

template <class T>
constexpr std::span<const T> SettingQuery::ListPage::rows_of(
    std::span<const T> list
) const noexcept {
    const RowIndex start = row_after(kListPageRows * std::uint32_t{v});
    return infra::affine::first_clamped(infra::affine::from_clamped(list, start), kListPageRows);
}

template <class T>
constexpr bool SettingQuery::ListPage::continues(std::span<const T> list) const noexcept {
    return !next().rows_of(list).empty();
}

}
