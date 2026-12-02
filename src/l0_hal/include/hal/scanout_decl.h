// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/fact.h"
#include "hal/scanout_limits.h"
#include "hal/types.h"
#include "infra/opt_ref.h"

namespace mister::hal {

class ScanoutDecl {
public:
    [[nodiscard]] static constexpr ScanoutDecl by_core() noexcept { return ScanoutDecl{}; }

    [[nodiscard]] static constexpr ScanoutDecl lw_block(
        Fact<LwOffset> at,
        ScanoutLimits limits
    ) noexcept {
        return ScanoutDecl{at, limits};
    }

    [[nodiscard]] constexpr infra::OptRef<const Fact<LwOffset>> block() const noexcept {
        return block_ ? infra::OptRef<const Fact<LwOffset>>{*block_}
                      : infra::OptRef<const Fact<LwOffset>>{};
    }

    [[nodiscard]] constexpr infra::OptRef<const ScanoutLimits> limits() const noexcept {
        return block_ ? infra::OptRef<const ScanoutLimits>{limits_}
                      : infra::OptRef<const ScanoutLimits>{};
    }

    [[nodiscard]] constexpr bool measured() const noexcept { return !block_ || block_->measured(); }

    [[nodiscard]] constexpr FactStanding standing() const noexcept {
        return block_ ? block_->standing() : FactStanding::Measured;
    }

private:
    constexpr ScanoutDecl() noexcept = default;

    constexpr ScanoutDecl(Fact<LwOffset> at, ScanoutLimits limits) noexcept
        : block_(at),
          limits_(limits) {}

    std::optional<Fact<LwOffset>> block_;
    ScanoutLimits limits_{};
};

}
