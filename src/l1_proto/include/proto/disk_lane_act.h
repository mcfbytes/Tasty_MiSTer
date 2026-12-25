// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/types.h"
#include "proto/link_sel.h"

namespace mister::proto {

enum class LaneNeed : std::uint8_t { RequestWord, LongFrame };

struct DiskLaneAct {
    LaneNeed needs = LaneNeed::RequestWord;
    LinkSel select = LinkSel::Io;

    std::optional<hal::LinkWord> opcode{};

    bool captures = false;
};

}
