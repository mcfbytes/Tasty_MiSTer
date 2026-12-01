// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>
#include <utility>
#include <variant>

#include "hal/base_generation.h"
#include "hal/core_name.h"
#include "hal/lw_map_generation.h"
#include "hal/rbf_digest.h"
#include "hal/ref_clock_hz.h"
#include "infra/opt_ref.h"

namespace mister::hal {

enum class DarkWhy : std::uint8_t {
    NoManifest,
    Unparsable,
    ShaDiffers,
    BaseNotTheFiles,
    UnknownMap
};

[[nodiscard]] constexpr std::string_view name(DarkWhy w) noexcept {
    switch (w) {
        case DarkWhy::NoManifest:
            return "no manifest";
        case DarkWhy::Unparsable:
            return "the manifest is unparsable";
        case DarkWhy::ShaDiffers:
            return "rbf_sha256 is not the file's";
        case DarkWhy::BaseNotTheFiles:
            return "base_generation is not the file's own";
        case DarkWhy::UnknownMap:
            return "an LW map generation this host does not know";
    }
    return "dark";
}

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

    struct LoadDark {
        DarkWhy why;
    };

    using Arm = std::variant<NoGate, Enter, LoadDark>;
    static_assert(std::variant_size_v<Arm> == 3);

    constexpr EntryVerdict() noexcept = default;

    [[nodiscard]] static constexpr EntryVerdict no_gate() noexcept { return EntryVerdict{}; }

    [[nodiscard]] static constexpr EntryVerdict enter(const Enter& e) noexcept {
        return EntryVerdict{Arm{e}};
    }

    [[nodiscard]] static constexpr EntryVerdict dark(DarkWhy why) noexcept {
        return EntryVerdict{Arm{LoadDark{why}}};
    }

    [[nodiscard]] infra::OptRef<const Enter> as_enter() const noexcept {
        return infra::opt_ref_of(std::get_if<Enter>(&arm_));
    }

    [[nodiscard]] infra::OptRef<const LoadDark> as_dark() const noexcept {
        return infra::opt_ref_of(std::get_if<LoadDark>(&arm_));
    }

private:
    constexpr explicit EntryVerdict(Arm arm) noexcept : arm_(std::move(arm)) {}

    Arm arm_{};
};

}
