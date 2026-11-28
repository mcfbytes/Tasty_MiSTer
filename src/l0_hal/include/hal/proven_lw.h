// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>

#include "hal/fabric_reachable.h"
#include "hal/phys_region.h"
#include "hal/reg_block.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/mmio_region.h"
#include "os/types.h"

namespace mister::hal {

struct BoardProfile;

struct ProvenLwNode {
    os::UioMinor minor{};
    PhysRegion window{};
};

class ProvenLw {
public:
    [[nodiscard]] reg::Block block() const noexcept;

    [[nodiscard]] static Ex<ProvenLw> over_fd(
        const FabricReachable& proof,
        int fd,
        PhysRegion lw_window,
        LwOffset at,
        LwExtent len
    );

    ProvenLw(ProvenLw&&) noexcept = default;
    ProvenLw& operator=(ProvenLw&&) noexcept = default;
    ProvenLw(const ProvenLw&) = delete;
    ProvenLw& operator=(const ProvenLw&) = delete;
    ~ProvenLw() = default;

private:
    ProvenLw(os::MmioRegion pages, LwOffset at) noexcept : pages_(std::move(pages)), at_(at) {}

    os::MmioRegion pages_;
    LwOffset at_;
};

[[nodiscard]] Ex<ProvenLwNode> resolve_proven_lw(const char* sysfs_root, const BoardProfile& row);

[[nodiscard]] Ex<ProvenLw> map_proven_lw(
    const BoardProfile& row,
    const FabricReachable& proof,
    LwOffset at,
    LwExtent len
);

}
