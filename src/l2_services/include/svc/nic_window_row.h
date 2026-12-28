// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/park_timeout.h"
#include "svc/nic_window_owner.h"

namespace mister::svc {

struct NicWindowRow {

    enum class Memory : std::uint8_t { StronglyOrdered, WriteCombined };

    Memory memory = Memory::StronglyOrdered;

    infra::ParkTimeout poll{};

    std::optional<NicWindowOwner> owner{};
};

inline constexpr NicWindowRow kNicWindow{
    .memory = NicWindowRow::Memory::WriteCombined,
    .poll = infra::ParkTimeout{1},
};

}
