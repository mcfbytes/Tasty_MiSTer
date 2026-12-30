// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "proto/autosave_policy.h"
#include "proto/save_stage_types.h"

namespace mister::svc {

struct SaveCopyNo {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr SaveCopyNo oldest_of(proto::SaveCopyCount keep) noexcept {
        return SaveCopyNo{keep.v};
    }

    [[nodiscard]] constexpr bool is_save() const noexcept { return v == 0; }

    [[nodiscard]] constexpr SaveCopyNo newer() const noexcept { return SaveCopyNo{v - 1u}; }

    [[nodiscard]] constexpr SaveCopyNo older() const noexcept { return SaveCopyNo{v + 1u}; }

    [[nodiscard]] constexpr std::string_view digit() const noexcept {
        return std::string_view{"0123456789"}.substr(v, 1);
    }

    friend constexpr bool operator==(SaveCopyNo, SaveCopyNo) = default;
};

inline constexpr SaveCopyNo kNewestSaveCopy{1};
static_assert(proto::kSaveCopiesMax.v <= 9, "a copy's number is one digit");

}
