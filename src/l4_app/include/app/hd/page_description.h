// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "app/percent.h"
#include "app/hd/tier_set.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"

namespace mister::app::hd {

struct PageDescription {
    static constexpr std::size_t kMaxRows = 12;

    enum class RowKind : std::uint8_t { Action, Submenu, Value, Separator, Text, Bar };

    enum class Shape : std::uint8_t { List, Choice, Loading };

    enum class RowIcon : std::uint8_t {
        None,
        Folder,
        Archive,
        Up,
        Recent,
        Cores,
        Bluetooth,
        Settings
    };

    struct Row {
        FixedStr<128, StrFit::Clip> label{};
        FixedStr<24, StrFit::Clip> value{};
        RowKind kind = RowKind::Action;
        RowIcon icon = RowIcon::None;
        RowTier tier = RowTier::Place;
        bool enabled = true;
        bool selected = false;
        bool steps = false;
        std::uint8_t fill = 0;
        friend bool operator==(const Row&, const Row&) = default;
    };

    FixedStr<48, StrFit::Clip> title{};

    [[nodiscard]] constexpr RowCount listed() const noexcept {
        return std::min(row_count, RowCount::truncating(kMaxRows));
    }

    [[nodiscard]] constexpr const Row& row(RowIndex at) const noexcept {
        return infra::at_index(rows, at);
    }

    FixedStr<48, StrFit::Clip> crumb{};

    FixedStr<64, StrFit::Clip> subtitle{};
    std::array<Row, kMaxRows> rows{};

    RowCount row_count{};
    RowIndex first{};
    RowCount total{};
    RowCount pinned{};
    Shape shape = Shape::List;

    char letter = '\0';
    FixedStr<48, StrFit::Clip> footer{};

    struct Hub {
        struct Item {
            FixedStr<32, StrFit::Clip> label{};
            RowIcon icon = RowIcon::None;
            bool enabled = true;
            friend bool operator==(const Item&, const Item&) = default;
        };

        std::array<Item, kMaxRows> items{};
        std::uint8_t count = 0;

        std::uint8_t open = 0;

        std::uint8_t depth = 0;
        friend bool operator==(const Hub&, const Hub&) = default;
    };

    Hub hub{};

    struct Gauge {
        enum class Kind : std::uint8_t { Indeterminate, Determinate, Complete };
        Kind kind = Kind::Indeterminate;
        Percent fill{};
        friend bool operator==(const Gauge&, const Gauge&) = default;
    };

    Gauge gauge{};
    friend bool operator==(const PageDescription&, const PageDescription&) = default;
};

static_assert(std::is_trivially_copyable_v<PageDescription>);

}
