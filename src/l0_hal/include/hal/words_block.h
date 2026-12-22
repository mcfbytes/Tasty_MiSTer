// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "hal/reg_access.h"
#include "hal/types.h"
#include "hal/words_types.h"

namespace mister::hal {

struct WordsBlock {
    enum class Reg : std::uint32_t { Count = 0x00 };
    static constexpr std::size_t kSize = 0x100;
    static constexpr RegAccess kAccess = RegAccess::ReadWrite;

    [[nodiscard]] static constexpr Reg descriptor_of(WordRoleIndex i) noexcept {
        return i.entry_at().reg_in<WordsBlock>();
    }

    [[nodiscard]] static constexpr Reg offset_of(WordRoleIndex i) noexcept {
        return i.entry_at().plus(LwOffset{LwOffset::kDword}).reg_in<WordsBlock>();
    }
};

static_assert(
    (WordRoleIndex{} + WordRoleCount::kMost).entry_at()
            <= LwExtent::of_layout<WordsBlock>().from_origin()
        && (WordRoleIndex{} + WordRoleCount::kMost + WordRoleCount{1}).entry_at()
            > LwExtent::of_layout<WordsBlock>().from_origin(),
    "the longest role table fits the block, and one role more does not"
);

}
