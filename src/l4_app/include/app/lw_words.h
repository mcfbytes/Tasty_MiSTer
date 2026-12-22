// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>

#include "app/lw_grant_stamp.h"
#include "app/lw_word.h"
#include "hal/reg_block.h"
#include "hal/register_window.h"
#include "hal/word_cell.h"
#include "hal/words_block.h"
#include "hal/words_types.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link/word_role_entry.h"
#include "proto/link/word_role_table.h"
#include "proto/link/words_block_decl.h"
#include "proto/word_role.h"

namespace mister::app {

class LwWords {
    TASTY_SEAT_RESIDENT(Main);

public:
    LwWords(
        hal::RegisterWindow<hal::WordsBlock> regs,
        proto::link::WordsBlockDecl block,
        proto::link::WordRoleTable roles
    ) noexcept
        : regs_(std::move(regs)),
          block_(block),
          roles_(roles) {}

    [[nodiscard]] const proto::link::WordsBlockDecl& block() const noexcept { return block_; }

    [[nodiscard]] const proto::link::WordRoleTable& roles() const noexcept { return roles_; }

    [[nodiscard]] LwGrantStamp& stamp() noexcept { return stamp_; }

    [[nodiscard]] const LwGrantStamp& stamp() const noexcept { return stamp_; }

    template <class Owner>
    [[nodiscard]] Ex<LwWord<Owner>> carve(proto::WordRole role) noexcept {
        const auto at = roles_.find(role);
        if (!at)
            return std::unexpected(role.refusal(Errc::not_found, ERR_SITE()));
        if (out_[*at])
            return std::unexpected(role.refusal(Errc::busy, ERR_SITE()));
        const proto::link::WordRoleEntry& entry = roles_.entry(*at);
        const hal::reg::Lend lend = regs_.lend().within(
            entry.at,
            hal::LwExtent::of_layout<hal::WordCell>()
        );
        if (!lend.lent())
            return std::unexpected(entry.at.refusal(Errc::slot_range, ERR_SITE()));
        out_[*at] = true;
        return LwWord<Owner>{
            hal::RegisterWindow<hal::WordCell>::borrow(hal::reg::Block::redeem(lend)),
            entry,
            *at
        };
    }

    template <class Owner>
    void home(LwWord<Owner>&& word) noexcept {
        LwWord<Owner> mine = std::move(word);
        if (const auto held = out_.find(mine.slot_))
            *held = false;
    }

    [[nodiscard]] bool carved() const noexcept {
        for (const bool b : out_)
            if (b)
                return true;
        return false;
    }

private:
    hal::RegisterWindow<hal::WordsBlock> regs_;
    proto::link::WordsBlockDecl block_;
    proto::link::WordRoleTable roles_;
    LwGrantStamp stamp_{};
    infra::IndexedArray<bool, hal::WordRoleCount::kMost.size(), hal::WordRoleIndex> out_{};
};

}
