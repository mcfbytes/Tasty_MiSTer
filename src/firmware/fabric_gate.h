// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/board_link.h"
#include "hal/board_profile.h"
#include "session_mode.h"

namespace mister::fw {

struct GateRead {
    hal::LinkStanding standing;
    std::optional<bool> ready;
};

[[nodiscard]] GateRead read_gate(const hal::IBoardLink& link);

enum class GateVerdict : std::uint8_t { Continue, ContinueDark, QuitClean, Fail };

[[nodiscard]] GateVerdict gate_verdict(
    GateRead read,
    const hal::BoardProfile& board,
    const SessionMode::Traits& traits
) noexcept;

}
