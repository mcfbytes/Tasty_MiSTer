// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

#include "hal/fabric_reachable.h"
#include "hal/phys_region.h"
#include "hal/reg_block.h"
#include "hal/reg_lend.h"
#include "hal/types.h"
#include "infra/seat.h"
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
    TASTY_SEAT_RESIDENT(Main);

public:
    enum class Span : std::uint8_t { ThroughBlock, Window };

    [[nodiscard]] reg::Block block() const noexcept;

    [[nodiscard]] os::MapLength mapped() const noexcept;

    [[nodiscard]] reg::Lend origin_lend() const noexcept;

    [[nodiscard]] static Ex<ProvenLw> over_fd(
        const FabricReachable& proof,
        int fd,
        PhysRegion lw_window,
        LwOffset at,
        LwExtent len,
        Span span
    );

    ProvenLw(ProvenLw&&) noexcept = default;
    ProvenLw& operator=(ProvenLw&&) noexcept = default;
    ProvenLw(const ProvenLw&) = delete;
    ProvenLw& operator=(const ProvenLw&) = delete;
    ~ProvenLw() = default;

private:
    friend class LwViewHold;
    [[nodiscard]] Ex<reg::Block> view_at(LwOffset off, LwExtent len) const noexcept;

    ProvenLw(os::MmioRegion pages, LwOffset at, LwExtent len) noexcept
        : pages_(std::move(pages)),
          at_(at),
          len_(len) {}

    os::MmioRegion pages_;
    LwOffset at_;
    LwExtent len_;
};

[[nodiscard]] Ex<ProvenLwNode> resolve_proven_lw(const char* sysfs_root, const BoardProfile& row);

[[nodiscard]] Ex<ProvenLw> map_proven_lw(
    const BoardProfile& row,
    const FabricReachable& proof,
    LwOffset at,
    LwExtent len,
    ProvenLw::Span span
);

}
