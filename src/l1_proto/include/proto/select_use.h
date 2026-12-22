// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "proto/link_sel.h"

namespace mister::proto {

enum class SelectUse : std::uint8_t { Registers, FileIo, CoreOwned };

struct SelectUses {
    SelectUse io = SelectUse::Registers;
    SelectUse fpga = SelectUse::FileIo;

    [[nodiscard]] constexpr bool lane_may_play(LinkSel s) const noexcept {
        switch (s) {
            case LinkSel::Io:
                return io != SelectUse::CoreOwned;
            case LinkSel::Fpga:
                return fpga != SelectUse::CoreOwned;
            case LinkSel::Osd:
            case LinkSel::OsdHdmi:
            case LinkSel::OsdVga:
                return true;
        }
        return false;
    }

    friend constexpr bool operator==(SelectUses, SelectUses) = default;
};

inline constexpr SelectUses kStockSelects{};

static_assert(
    kStockSelects.lane_may_play(LinkSel::Io) && kStockSelects.lane_may_play(LinkSel::Fpga),
    "an undeclared core is today's grant: both selects play"
);
static_assert(
    !SelectUses{.fpga = SelectUse::CoreOwned}.lane_may_play(LinkSel::Fpga)
        && SelectUses{.fpga = SelectUse::CoreOwned}.lane_may_play(LinkSel::Io),
    "a core-owned select never plays; the other is unaffected"
);

}
