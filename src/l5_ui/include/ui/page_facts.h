// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "ui/types.h"

namespace mister::ui {

enum class PageKeys : std::uint8_t { Menu, Below, Terminal };

struct PageFacts {

    RowCount osd_rows{kFullOsdRows};

    std::chrono::milliseconds auto_pop{0};

    bool has_title_strip = true;

    PageKeys keys{PageKeys::Menu};

    bool allows_global_hotkeys = true;
    bool counts_as_menu_present = true;

    bool captures_keys = false;

    bool takes_presses = false;

    bool allows_cfg_switch = false;

    bool wake_every_round = false;

    bool repeat_all_keys = false;

    bool takes_osd_button_backspace = false;

    bool overlay_slot = false;

    bool loading_bar = false;

    bool front_page = false;

    bool indicator_board = false;

    bool osd_dark = false;

    bool outlives_root = false;

    bool holds_core_notice = false;

    bool outranks_load = false;

    friend constexpr bool operator==(const PageFacts&, const PageFacts&) = default;
};

inline constexpr PageFacts kDefaultPageFacts{};

}
