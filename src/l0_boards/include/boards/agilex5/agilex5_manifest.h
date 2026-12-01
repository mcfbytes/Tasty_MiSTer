// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "hal/core_name.h"
#include "hal/lw_map_generation.h"
#include "hal/rbf_digest.h"
#include "hal/ref_clock_hz.h"
#include "hal/hps_io_hash.h"
#include "hal/types.h"
#include "os/types.h"

namespace mister::boards::agilex5 {

struct CoreManifest {
    static constexpr std::size_t kMaxBytes = 4096;
    hal::CoreName core;
    hal::RbfDigest rbf;
    hal::HpsIoHash hps_io;
    os::SeekOffset hash_at;
    hal::RefClockHz refclk;
    hal::LwMapGeneration map;
    hal::LwOffset shell;
    hal::LwOffset pair;
    hal::LwOffset window;
    hal::LwExtent window_size;

    [[nodiscard]] static std::optional<CoreManifest> parse(std::string_view json) noexcept;
};

struct ManifestMap {
    static constexpr hal::LwOffset kShell{0x1'0000u};
    static constexpr hal::LwOffset kPair{0x1'0100u};
    static constexpr hal::LwOffset kWindow{0x4'0000u};
    static constexpr hal::LwExtent kWindowSize{0x8'0000u};
};

}
