// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "hal/axi.h"
#include "hal/board_id.h"
#include "hal/fpga_aperture.h"
#include "hal/phys_region.h"
#include "hal/types.h"
#include "infra/ordinal_rows.h"
#include "os/types.h"

namespace mister::hal {

static_assert(regions::kLenUnsourced == 0u, "FpgaAperture::sourced() reads a zero extent");

inline constexpr FpgaAperture kUnsourcedFpgaMem{
    {os::PhysAddr{0u}, regions::kLenUnsourced, "unsourced"},
    0u,
    FabricAddr{}
};

struct BoardAperture {
    BoardId board;
    FpgaAperture ap;
};

inline constexpr auto kBoardApertures = std::to_array<BoardAperture>({
    {BoardId::De10Nano,
     {{kFpgaMemBase, 0x2000'0000u, "fpga-ddr"}, kFpgaMemMask, kFpgaMemFabricBase}},
    {BoardId::De25Nano,
     {{os::PhysAddr{0xA000'0000u}, 0x2000'0000u, "fpga-ddr"},
      0x1FFF'FFFFu,
      FabricAddr{0x2000'0000u}}},
    {BoardId::Zynq7000, kUnsourcedFpgaMem},
    {BoardId::SpiSbc, kUnsourcedFpgaMem},
});
static_assert(
    infra::rows_are_ordinal<kBoardCount>(kBoardApertures, &BoardAperture::board),
    "aperture row i must name BoardId i, one row per BoardId"
);

[[nodiscard]] constexpr const FpgaAperture& aperture_of(BoardId id) noexcept {
    for (const BoardAperture& row : kBoardApertures) {
        if (row.board == id)
            return row.ap;
    }
    return kUnsourcedFpgaMem;
}

template <class Pred>
consteval bool every_sourced_aperture(Pred pred) {
    for (const BoardAperture& row : kBoardApertures) {
        if (!row.ap.sourced())
            continue;
        if (!pred(row.ap))
            return false;
    }
    return true;
}

}
