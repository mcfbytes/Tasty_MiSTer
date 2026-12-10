// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "svc/types.h"

namespace mister::svc::input {

inline constexpr std::size_t kLocksPerPlayer = 8;
inline constexpr std::size_t kLockPatternChars = 255;

using LockPattern = FixedStr<kLockPatternChars + 1, StrFit::Reject>;

struct PlayerLocks {
    using List = std::array<LockPattern, kLocksPerPlayer>;
    infra::IndexedArray<List, kMaxPlayers, PlayerIndex> lists{};

    struct Probe {
        std::string_view id;
        std::string_view sysfs;
        std::string_view unique;
    };

    [[nodiscard]] std::optional<PlayerIndex> player_for(const Probe& device) const noexcept;
    [[nodiscard]] bool empty() const noexcept;
};

}
