// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "app/types.h"
#include "infra/ordinal_rows.h"

namespace mister::app::hd {

struct HdStyle {
    Rgb888 primary{};
    Rgb888 accent{};
    Rgb888 text{};
    Rgb888 warning{};
};

inline constexpr Rgb888 kHdPresetWarning{0xd6453du};

inline constexpr HdStyle kZaparooDark{
    .primary = Rgb888{0x050608u},
    .accent = Rgb888{0x168bffu},
    .text = Rgb888{0xf7f7f5u},
    .warning = kHdPresetWarning,
};

enum class HdPresetId : std::uint8_t {
    ZaparooDark,
    ClassicPurple,
    AmberPhosphor,
    GameBoy,
    Nes,
    Graphite,
    SixteenBitBlue,
    kCount
};

struct HdPresetRow {
    HdPresetId id;
    HdStyle style;
};

inline constexpr std::array<HdPresetRow, 7> kHdPresetRows{{
    {.id = HdPresetId::ZaparooDark, .style = kZaparooDark},
    {.id = HdPresetId::ClassicPurple,
     .style =
         HdStyle{
             .primary = Rgb888{0x120e26u},
             .accent = Rgb888{0xffbc4du},
             .text = Rgb888{0xf2eeffu},
             .warning = kHdPresetWarning
         }},
    {.id = HdPresetId::AmberPhosphor,
     .style =
         HdStyle{
             .primary = Rgb888{0x100b00u},
             .accent = Rgb888{0xffb000u},
             .text = Rgb888{0xffcc66u},
             .warning = kHdPresetWarning
         }},
    {.id = HdPresetId::GameBoy,
     .style =
         HdStyle{
             .primary = Rgb888{0x041004u},
             .accent = Rgb888{0xb4d420u},
             .text = Rgb888{0x9bbc0fu},
             .warning = kHdPresetWarning
         }},
    {.id = HdPresetId::Nes,
     .style =
         HdStyle{
             .primary = Rgb888{0x0d0d0du},
             .accent = Rgb888{0xf83800u},
             .text = Rgb888{0xfcfcfcu},
             .warning = kHdPresetWarning
         }},
    {.id = HdPresetId::Graphite,
     .style =
         HdStyle{
             .primary = Rgb888{0x0e1116u},
             .accent = Rgb888{0x46d9a8u},
             .text = Rgb888{0xeef1f5u},
             .warning = kHdPresetWarning
         }},
    {.id = HdPresetId::SixteenBitBlue,
     .style = HdStyle{
         .primary = Rgb888{0x181858u},
         .accent = Rgb888{0xf8d848u},
         .text = Rgb888{0xf8f8f8u},
         .warning = kHdPresetWarning
     }},
}};

static_assert(
    infra::rows_are_ordinal(kHdPresetRows, &HdPresetRow::id),
    "one preset row per HdPresetId, in enum order"
);

inline constexpr std::array<HdStyle, kHdPresetRows.size()> kHdPresets = [] {
    std::array<HdStyle, kHdPresetRows.size()> styles{};
    for (std::size_t i = 0; i < styles.size(); ++i)
        styles[i] = kHdPresetRows[i].style;
    return styles;
}();

[[nodiscard]] constexpr const HdStyle& hd_preset(HdPresetId id) noexcept {
    return kHdPresetRows[static_cast<std::size_t>(id)].style;
}

}
