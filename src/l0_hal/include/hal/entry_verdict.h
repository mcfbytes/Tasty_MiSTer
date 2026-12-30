// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>
#include <variant>

#include "hal/base_generation.h"
#include "hal/core_name.h"
#include "hal/lw_map_generation.h"
#include "hal/rbf_digest.h"
#include "hal/ref_clock_hz.h"
#include "infra/opt_ref.h"

namespace mister::hal {

class EntryVerdict {
public:
    struct NoGate {
        friend constexpr bool operator==(NoGate, NoGate) = default;
    };

    struct Enter {
        BaseGeneration base;
        LwMapGeneration map;
        RefClockHz refclk;
        RbfDigest rbf;
        CoreName core;
    };

    using Arm = std::variant<NoGate, Enter>;
    static_assert(std::variant_size_v<Arm> == 2);

    constexpr EntryVerdict() noexcept = default;

    [[nodiscard]] static constexpr EntryVerdict no_gate() noexcept { return EntryVerdict{}; }

    [[nodiscard]] static constexpr EntryVerdict enter(const Enter& e) noexcept {
        return EntryVerdict{Arm{e}};
    }

    [[nodiscard]] infra::OptRef<const Enter> as_enter() const noexcept {
        return infra::opt_ref_of(std::get_if<Enter>(&arm_));
    }

private:
    constexpr explicit EntryVerdict(Arm arm) noexcept : arm_(std::move(arm)) {}

    Arm arm_{};
};

}
