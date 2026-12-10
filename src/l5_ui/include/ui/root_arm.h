// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "ui/page_id.h"

namespace mister::ui {

enum class RootArm : std::uint8_t {
    HdMenu,
    CoreSettings,
    CoreOptions,
    System,
    kCount,
};

struct RootRow {
    RootArm arm;
    PageId page;
    std::string_view evidence;
};

inline constexpr std::array<RootRow, static_cast<std::size_t>(RootArm::kCount)> kRootArms{{
    {RootArm::HdMenu,
     PageId::HdMenu,
     "the HD root, ahead of every classic arm; it holds only on a Present HdPresence verdict"},
    {RootArm::CoreSettings,
     PageId::CoreSettings,
     "menu.cpp:1621 — MENU_NONE2 routes a core with its own hardcoded tree "
     "BEFORE the generic arm; the predicate is `the core declared option "
     "rows`, never a core name"},
    {RootArm::CoreOptions,
     PageId::CoreOptions,
     "req / menu.cpp:1644-1648 — MENU_NONE2's UNCONDITIONAL else arm "
     "reaches MENU_GENERIC_MAIN1; has_menu() (menu.cpp:1640) guards only "
     "the Win+Menu chord that goes to MENU_COMMON1 instead"},
    {RootArm::System,
     PageId::System,
     "menu.cpp:2230-2236 — stock falls to MENU_COMMON1; PageId::Common "
     "has no factory in this tree, so System is the fallback (item)"},
}};

consteval bool root_arms_are_indexed_by_arm() {
    for (std::size_t i = 0; i < kRootArms.size(); ++i) {
        if (static_cast<std::size_t>(kRootArms[i].arm) != i)
            return false;
    }
    return true;
}

static_assert(
    root_arms_are_indexed_by_arm(),
    "the array IS the priority order; an index that does not match "
    "its arm means the order was silently reshuffled"
);

}
