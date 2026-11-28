// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/fact.h"
#include "hal/types.h"
#include "infra/opt_ref.h"

namespace mister::hal {

class ScanoutDecl {
public:
    [[nodiscard]] static constexpr ScanoutDecl by_core() noexcept { return ScanoutDecl{}; }

    [[nodiscard]] static constexpr ScanoutDecl lw_block(Fact<LwOffset> at) noexcept {
        return ScanoutDecl{at};
    }

    [[nodiscard]] constexpr infra::OptRef<const Fact<LwOffset>> block() const noexcept {
        return block_ ? infra::OptRef<const Fact<LwOffset>>{*block_}
                      : infra::OptRef<const Fact<LwOffset>>{};
    }

    [[nodiscard]] constexpr bool measured() const noexcept { return !block_ || block_->measured(); }

private:
    constexpr ScanoutDecl() noexcept = default;

    constexpr explicit ScanoutDecl(Fact<LwOffset> at) noexcept : block_(at) {}

    std::optional<Fact<LwOffset>> block_;
};

}
