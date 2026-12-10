// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

#include "app/hd/icon_id.h"
#include "app/indicator_id.h"
#include "infra/fixed_str.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::app::hd {

enum class HdHeaderSlot : std::uint8_t {
    Net,
    Bluetooth,
    Rt,
    Pending,
    Unsaved,
    Profile,
    Sdram,
    kCount
};

inline constexpr std::size_t kHdClockChars = 5;
using HdClockText = FixedStr<kHdClockChars + 1, StrFit::Clip>;

struct HdStatusSlots {
    TASTY_SEAT_EXEMPT(component);

    std::array<IconId, infra::ordinal(HdHeaderSlot::kCount)> icons{};
    HdClockText clock{};

    IndicatorSet indicators{};

    [[nodiscard]] constexpr IconId at(HdHeaderSlot slot) const noexcept {
        return icons[infra::ordinal(slot)];
    }

    constexpr void set(HdHeaderSlot slot, IconId icon) noexcept {
        icons[infra::ordinal(slot)] = icon;
    }

    friend bool operator==(const HdStatusSlots&, const HdStatusSlots&) = default;
};

static_assert(std::is_trivially_copyable_v<HdStatusSlots>);
static_assert(std::is_nothrow_default_constructible_v<HdStatusSlots>);

struct HdIndicatorMark {
    IndicatorId id;
    IconId icon;
    std::string_view word;
};

inline constexpr PerIndicator<HdIndicatorMark> kHdIndicatorMarks{{
    {IndicatorId::Saved, IconId::Saved, "Saved"},
    {IndicatorId::SaveFailed, IconId::Warning, "Save failed"},
}};

consteval bool hd_indicator_marks_follow_ids() {
    for (std::size_t i = 0; i < kHdIndicatorMarks.size(); ++i) {
        if (infra::ordinal(kHdIndicatorMarks[i].id) != i)
            return false;
        if (kHdIndicatorMarks[i].icon == IconId::None || kHdIndicatorMarks[i].word.empty())
            return false;
    }
    return true;
}

static_assert(
    hd_indicator_marks_follow_ids(),
    "kHdIndicatorMarks holds one icon and one word per IndicatorId"
);

}
