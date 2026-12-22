// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "hal/reg_word.h"
#include "hal/words_types.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "proto/link/word_role_entry.h"
#include "proto/word_role.h"

namespace mister::proto::link {

class WordRoleTable {
public:
    [[nodiscard]] static Ex<WordRoleTable> decode(std::span<const hal::RegWord> words) noexcept;

    [[nodiscard]] hal::WordRoleCount count() const noexcept { return count_; }

    [[nodiscard]] const WordRoleEntry& entry(hal::WordRoleIndex i) const noexcept {
        return rows_[i];
    }

    [[nodiscard]] std::optional<hal::WordRoleIndex> find(WordRole role) const noexcept;

private:
    infra::IndexedArray<WordRoleEntry, hal::WordRoleCount::kMost.size(), hal::WordRoleIndex>
        rows_{};
    hal::WordRoleCount count_{};
};

}
