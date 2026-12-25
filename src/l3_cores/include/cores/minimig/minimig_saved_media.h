// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>

#include "cores/config_codec.h"
#include "cores/host_policy.h"
#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_config.h"
#include "cores/minimig/minimig_core.h"
#include "cores/minimig/minimig_hard_disks.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::cores::minimig {

class MinimigSavedMedia final : public ISavedMedia {
    TASTY_SEAT_EXEMPT(boot);

public:
    [[nodiscard]] std::string media_path(
        std::span<const std::byte> config,
        proto::IoIndex io
    ) const override {
        const std::optional<MinimigConfig> cfg = decode<MinimigConfig>(config);
        if (!cfg)
            return {};
        if (io == MinimigCore::kKickstartSlot)
            return std::string{cfg->kickstart()};
        if (io == MinimigCore::kExtRomSlot)
            return std::string{cfg->ext_rom()};
        if (const auto disk = hard_disk_on(io))
            return std::string{cfg->drive_image(disk->drive)};
        if (const auto drive = cd_drive_on(io))
            return std::string{cfg->drive_image(drive->drive)};
        return {};
    }
};

inline constexpr MinimigSavedMedia kMinimigSavedMedia{};

}
