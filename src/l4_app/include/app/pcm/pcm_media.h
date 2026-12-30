// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/path_text.h"
#include "cores/pcm_source_row.h"
#include "hal/fpga_memory.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/release_gen.h"

namespace mister::app::pcm {

struct PcmMedia {
    TASTY_SEAT_MEDIATOR(Any, Any);

    static constexpr bool kResetOnReap = true;
    std::optional<hal::FpgaMemory> ring{};

    PathText sheet{};
    cores::PcmSourceRow source{};

    xthread::ReleaseGen stamp{};
};

}
