// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>

#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_config.h"
#include "cores/minimig/minimig_fact.h"
#include "cores/minimig/minimig_options.h"
#include "proto/types.h"

namespace mister::cores::minimig {

inline constexpr proto::IoIndex kStartCd32Slot{12};
inline constexpr proto::IoIndex kStartCdtvSlot{13};

struct StartGame {
    proto::IoIndex slot;
    MinimigOption row;
    CdDriveRow disc;
    MinimigConfig::Preset preset;

    proto::FileSize half;
    proto::FileSize ext;
    MinimigFact whole_fact;
    MinimigFact split_fact;

    struct Roms {
        proto::FileSize kickstart{};
        proto::FileSize ext{};
    };

    [[nodiscard]] constexpr bool startable(Roms roms) const noexcept {
        return roms.kickstart >= MinimigConfig::kWholeKickstart
            || (roms.kickstart >= half && roms.ext >= ext);
    }

    [[nodiscard]] constexpr MinimigFact fact_for(proto::FileSize kickstart) const noexcept {
        return kickstart >= MinimigConfig::kWholeKickstart ? whole_fact : split_fact;
    }
};

inline constexpr auto kStartGames = std::to_array<StartGame>({
    {.slot = kStartCd32Slot,
     .row = MinimigOption::StartCd32,
     .disc = kCdDrives[0],
     .preset = MinimigConfig::Preset::Cd32,
     .half = proto::FileSize{512u * 1024u},
     .ext = proto::FileSize{512u * 1024u},
     .whole_fact = MinimigFact::PresetCd32Whole,
     .split_fact = MinimigFact::PresetCd32Split},
    {.slot = kStartCdtvSlot,
     .row = MinimigOption::StartCdtv,
     .disc = kCdDrives[1],
     .preset = MinimigConfig::Preset::Cdtv,
     .half = proto::FileSize{256u * 1024u},
     .ext = proto::FileSize{256u * 1024u},
     .whole_fact = MinimigFact::PresetCdtvWhole,
     .split_fact = MinimigFact::PresetCdtvSplit},
});

[[nodiscard]] constexpr std::optional<StartGame> start_game_on(proto::IoIndex slot) noexcept {
    for (const StartGame& game : kStartGames)
        if (game.slot == slot)
            return game;
    return std::nullopt;
}

}
