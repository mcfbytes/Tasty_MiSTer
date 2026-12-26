// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/seat.h"
#include "proto/types.h"

namespace mister::cores {

enum class SaveLoadVerdict : std::uint8_t { Loaded, NotLoading };

struct SaveLoad {
    TASTY_SEAT_EXEMPT(const_shared);
    proto::ActKey act{};
    std::optional<SaveLoadVerdict> answer{};
};

constexpr void set_verdict(SaveLoad& level, SaveLoadVerdict v) noexcept {
    level.answer = v;
}

}
