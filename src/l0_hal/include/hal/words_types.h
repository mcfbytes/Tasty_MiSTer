// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/reg_word.h"
#include "hal/types.h"
#include "infra/affine.h"
#include "infra/decimal_text.h"

namespace mister::hal {

struct WordRoleCount {
    std::uint8_t v = 0;
    using affine_count = WordRoleCount;

    enum EntryLayout : std::uint8_t { kEntryWords = 2 };

    static const WordRoleCount kMost;

    [[nodiscard]] static constexpr std::optional<WordRoleCount> of(RegWord count) noexcept;

    [[nodiscard]] constexpr std::size_t size() const noexcept { return v; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    template <class Word>
    [[nodiscard]] constexpr std::optional<std::span<Word>> table_in(
        std::span<Word> words
    ) const noexcept {
        const std::size_t table = 1u + std::size_t{kEntryWords} * v;
        if (words.size() < table)
            return std::nullopt;
        return words.first(table);
    }

    friend constexpr bool operator==(WordRoleCount, WordRoleCount) = default;
    friend constexpr auto operator<=>(WordRoleCount, WordRoleCount) = default;
};

inline constexpr WordRoleCount WordRoleCount::kMost{31};

constexpr std::optional<WordRoleCount> WordRoleCount::of(RegWord count) noexcept {
    if (count.v > kMost.v)
        return std::nullopt;
    return WordRoleCount{static_cast<std::uint8_t>(count.v)};
}

using WordRoleTableWords = std::
    array<RegWord, 1 + WordRoleCount::kEntryWords * WordRoleCount::kMost.size()>;

struct WordRoleIndex {
    std::uint8_t v = 0;
    using affine_count = WordRoleCount;
    using affine_index = WordRoleIndex;

    [[nodiscard]] constexpr LwOffset entry_at() const noexcept {
        return LwOffset{LwOffset::kDword * (1u + std::uint32_t{WordRoleCount::kEntryWords} * v)};
    }

    template <class Word>
    [[nodiscard]] constexpr std::span<Word, WordRoleCount::kEntryWords> entry_in(
        std::span<Word> table
    ) const noexcept {
        return table.subspan(1u + std::size_t{WordRoleCount::kEntryWords} * v)
            .template first<WordRoleCount::kEntryWords>();
    }

    friend constexpr bool operator==(WordRoleIndex, WordRoleIndex) = default;
    friend constexpr auto operator<=>(WordRoleIndex, WordRoleIndex) = default;
};

static_assert(infra::affine::Index<WordRoleIndex>);

}
