// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "cores/core_window_decl.h"
#include "cores/types.h"
#include "cores/window_spot.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "proto/types.h"

namespace mister::cores {

struct ShareRow {
    WindowSpot page{};
    proto::FileSize bytes{};
    infra::ParkTimeout poll{infra::kForever};
    std::string_view default_dir{};

    [[nodiscard]] constexpr Ex<hal::FabricRegion> region_in(
        std::span<const CoreWindowDecl> windows,
        const char* name
    ) const {
        const auto at = page.address_in(windows, hal::FabricAddr{});
        if (!at)
            return std::unexpected(at.error());
        if (bytes.high_word() != 0)
            return std::unexpected(page.offset.refusal(Errc::aperture_range, ERR_SITE()));
        return hal::FabricRegion{*at - hal::FabricAddr{}, bytes.low_word(), name};
    }
};

}
