// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <utility>

#include "hal/reg_block.h"
#include "hal/reg_lend.h"
#include "hal/reg_word.h"
#include "hal/register_window.h"
#include "hal/word_cell.h"
#include "hal/words_types.h"
#include "infra/seat.h"
#include "proto/link/word_role_entry.h"
#include "proto/word_role.h"

namespace mister::app {

class LwWords;

template <class Owner>
class LwWord {
    TASTY_SEAT_FROM(Owner);

public:
    LwWord(LwWord&&) noexcept = default;
    LwWord& operator=(LwWord&&) noexcept = default;
    LwWord(const LwWord&) = delete;
    LwWord& operator=(const LwWord&) = delete;

    [[nodiscard]] std::optional<hal::RegWord> read() const noexcept {
        TASTY_SEAT_BODY(SeatOwner);
        if (entry_.dir != proto::WordDir::Read)
            return std::nullopt;
        return regs_.read(hal::WordCell::Reg::Value);
    }

    [[nodiscard]] bool write(hal::RegWord w) noexcept {
        TASTY_SEAT_BODY(SeatOwner);
        if (entry_.dir != proto::WordDir::Write)
            return false;
        regs_.write(hal::WordCell::Reg::Value, w);
        return true;
    }

    [[nodiscard]] hal::reg::Lend lend() const noexcept {
        TASTY_SEAT_BODY(SeatOwner);
        return regs_.lend();
    }

    [[nodiscard]] proto::WordRole role() const noexcept { return entry_.role; }

    [[nodiscard]] proto::WordDir dir() const noexcept { return entry_.dir; }

private:
    friend class LwWords;

    LwWord(
        hal::RegisterWindow<hal::WordCell> regs,
        proto::link::WordRoleEntry entry,
        hal::WordRoleIndex slot
    ) noexcept
        : regs_(std::move(regs)),
          entry_(entry),
          slot_(slot) {}

    hal::RegisterWindow<hal::WordCell> regs_;
    proto::link::WordRoleEntry entry_;
    hal::WordRoleIndex slot_;
};

}
