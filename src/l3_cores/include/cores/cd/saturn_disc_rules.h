// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "proto/types.h"
#include "svc/disc/disc_identity.h"
#include "svc/disc/disc_rules.h"

namespace mister::cores::cd {

class SaturnDiscRules final : public svc::disc::IDiscRules {
public:
    constexpr SaturnDiscRules() noexcept = default;

    [[nodiscard]] svc::disc::DiscIdentity identify(
        const svc::disc::DiscGeometry& disc,
        svc::disc::IDiscReader& reader
    ) const noexcept override;

    [[nodiscard]] proto::BlockSize block_size() const noexcept override { return {}; }

    void fill(
        const svc::disc::DiscGeometry&,
        svc::disc::IDiscReader&,
        proto::Lba,
        std::span<std::uint8_t>
    ) const noexcept override {}
};

inline constexpr SaturnDiscRules kSaturnDiscRules{};

}
