// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/types.h"
#include "infra/index_set.h"
#include "infra/message_sum.h"
#include "proto/link_sel.h"

namespace mister::proto {

enum class LaneNeed : std::uint8_t { RequestWord, LongFrame, IdeFrames, kCount };

using LaneNeeds = infra::IndexSet<LaneNeed, infra::ordinal(LaneNeed::kCount), std::uint8_t>;

struct DiskLaneAct {
    LaneNeeds needs = LaneNeeds{}.with(LaneNeed::RequestWord);
    LinkSel select = LinkSel::Io;

    std::optional<hal::LinkWord> opcode{};

    bool captures = false;

    bool joins = false;

    [[nodiscard]] constexpr bool needs_only(LaneNeed need) const noexcept {
        return needs == LaneNeeds{}.with(need);
    }
};

}
