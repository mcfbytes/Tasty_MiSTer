// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "svc/disc/disc_geometry.h"
#include "svc/disc/disc_rules.h"

namespace mister::cores::pcfx {

class PcfxDiscRules final : public svc::disc::IDiscRules {
public:
    [[nodiscard]] proto::BlockSize block_size() const noexcept override;

    void fill(
        const svc::disc::DiscGeometry&,
        svc::disc::IDiscReader&,
        proto::Lba,
        std::span<std::uint8_t>
    ) const noexcept override;
};

inline constexpr PcfxDiscRules kPcfxDiscRules{};

}
