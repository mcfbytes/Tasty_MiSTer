// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "cores/drive_opcode.h"
#include "infra/indexed_array.h"
#include "infra/tally.h"
#include "proto/types.h"

namespace mister::cores {

struct DriveTally {
    infra::IndexedArray<infra::Tally, DriveOpcode::count(), DriveOpcode> commands{};
    infra::Tally replies{};
    infra::Tally deferred{};
    infra::Tally refused{};
    infra::Tally sectors{};
    infra::Tally resets{};
    infra::Tally media{};
    infra::Tally first_media{};
    infra::Tally passes{};
    infra::Tally saves_written{};
    infra::Tally save_load_failures{};
    infra::Tally saves_blocked{};
    infra::Tally save_erases_refused{};
    infra::Tally save_failures{};
    proto::ReplyWord status{};

    [[nodiscard]] constexpr infra::Tally commands_from(DriveOpcode first) const noexcept {
        infra::Tally all{};
        for (DriveOpcode op = first; op <= DriveOpcode::kLast; op = op.next())
            all.add(commands[op]);
        return all;
    }
};

static_assert(std::is_trivially_copyable_v<DriveTally>);

}
