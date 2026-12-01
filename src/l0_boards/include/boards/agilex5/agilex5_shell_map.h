// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>
#include <span>

#include "hal/lw_map_generation.h"
#include "hal/types.h"

namespace mister::boards::agilex5 {

struct ShellMap {
    hal::LwMapGeneration gen;
    hal::LwOffset caps;
    hal::LwOffset stat;
    hal::LwOffset ddr_ctrl;
    hal::LwOffset fabric_ctrl;
    hal::LwOffset ticks;
    hal::LwOffset pair_stat;
    hal::LwOffset pair_magic;
};

inline constexpr auto kShellMaps = std::to_array<ShellMap>({
    {.gen = hal::LwMapGeneration{1},
     .caps = hal::LwOffset{0x008u},
     .stat = hal::LwOffset{0x00Cu},
     .ddr_ctrl = hal::LwOffset{0x010u},
     .fabric_ctrl = hal::LwOffset{0x014u},
     .ticks = hal::LwOffset{0x018u},
     .pair_stat = hal::LwOffset{0x114u},
     .pair_magic = hal::LwOffset{0x11Cu}},
});

[[nodiscard]] constexpr std::optional<ShellMap> map_of(
    std::span<const ShellMap> maps,
    hal::LwMapGeneration g
) noexcept {
    for (const ShellMap& m : maps)
        if (m.gen == g)
            return m;
    return std::nullopt;
}

}
