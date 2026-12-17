// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

#include "app/hd/canvas_model.h"
#include "app/hd/icon_id.h"
#include "app/hd/row_marks.h"
#include "app/hd/tier_set.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/percent.h"
#include "infra/prelude.h"

namespace mister::app::hd {

struct HubDepth {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    friend constexpr bool operator==(HubDepth, HubDepth) = default;
    friend constexpr auto operator<=>(HubDepth, HubDepth) = default;
};

struct GroupLetter {
    char v = '\0';

    [[nodiscard]] static constexpr GroupLetter of(char c) noexcept {
        return (c == '#' || (c >= 'A' && c <= 'Z')) ? GroupLetter{c} : GroupLetter{};
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == '\0'; }

    [[nodiscard]] constexpr int rail_slot() const noexcept {
        if (v == '#')
            return 1;
        return empty() ? 0 : 2 + (v - 'A');
    }

    [[nodiscard]] constexpr std::array<char, 2> rail_text() const noexcept { return {v, '\0'}; }

    friend constexpr bool operator==(GroupLetter, GroupLetter) = default;
};

struct PageDescription {
    static constexpr std::size_t kMaxRows = 12;

    enum class RowKind : std::uint8_t {
        Action,
        Submenu,
        Value,
        Separator,
        Text,
        Bar,
        Toggle,
        Header,
        ReadOut,
    };

    enum class Shape : std::uint8_t { List, Choice, Loading, Canvas };

    struct Row {
        FixedStr<128, StrFit::Clip> label{};
        FixedStr<24, StrFit::Clip> value{};
        RowKind kind = RowKind::Action;

        IconId icon = IconId::None;
        IconId value_icon = IconId::None;
        RowMarks marks{};
        RowTier tier = RowTier::Place;

        bool enabled = true;
        bool selected = false;
        bool steps = false;
        infra::Percent fill{};
        friend bool operator==(const Row&, const Row&) = default;

        static constexpr std::string_view kInForce = "Current";

        [[nodiscard]] static Row of(RowKind kind, std::string_view label) noexcept {
            Row r{};
            r.kind = kind;
            (void)r.label.assign(label);
            return r;
        }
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

    GroupLetter letter{};
    FixedStr<48, StrFit::Clip> footer{};

    FixedStr<81, StrFit::Clip> help{};

    FixedStr<48, StrFit::Clip> key_line{};

    FixedStr<64, StrFit::Clip> banner{};

    struct Hub {
        struct Item {
            FixedStr<32, StrFit::Clip> label{};
            IconId icon = IconId::None;
            bool enabled = true;
            friend bool operator==(const Item&, const Item&) = default;
        };

        std::array<Item, kMaxRows> items{};
        RowCount count{};

        RowIndex open{};

        HubDepth depth{};
        friend bool operator==(const Hub&, const Hub&) = default;
    };

    Hub hub{};

    bool hub_icons = false;

    struct Gauge {
        enum class Kind : std::uint8_t { Indeterminate, Determinate, Complete };
        Kind kind = Kind::Indeterminate;
        infra::Percent fill{};
        friend bool operator==(const Gauge&, const Gauge&) = default;
    };

    Gauge gauge{};

    CanvasModel canvas{};

    enum class Confirm : std::uint8_t { South, East };
    Confirm confirm = Confirm::South;
    friend bool operator==(const PageDescription&, const PageDescription&) = default;
};

static_assert(std::is_trivially_copyable_v<PageDescription>);

}
