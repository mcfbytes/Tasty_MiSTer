// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"

namespace mister::app {
struct ConfigSlotTable;
class DipTable;
struct OptionTable;
}

namespace mister::app::recents {
class RecentGames;
}

namespace mister::proto {
class ItemTable;
}

namespace mister::ui {

class BootcoreCountdown;
struct CheatCursor;
struct CoreVerbs;
class HdFocusMemory;
class MenuLock;
class NowPlaying;
class OsdStylePreference;
class SavedBaseline;
struct StatusView;

struct MenuParts {
    TASTY_SEAT_RESIDENT(Ui);
    const proto::ItemTable& items;
    const StatusView& status;
    const app::OptionTable& options;
    const app::DipTable& dips;
    const app::ConfigSlotTable& config_slots;
    const CoreVerbs& verbs;
    const NowPlaying& now_playing;
    const app::recents::RecentGames& recent_games;
    const BootcoreCountdown& bootcore;
    OsdStylePreference& style;
    HdFocusMemory& hd_focus;
    SavedBaseline& baseline;
    MenuLock& lock;
    CheatCursor& cheat_cursor;
};

}
