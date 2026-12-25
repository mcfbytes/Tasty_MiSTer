// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "hal/types.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/link_frame.h"
#include "proto/uio_opcodes.h"

namespace mister::svc::video {

inline constexpr std::size_t kVideoWireWords = 26;

[[nodiscard]] Ex<void> emit_video_words(
    proto::ILinkFrame& frame,
    proto::UioOp opcode,
    std::span<const hal::LinkWord> words
);

[[nodiscard]] Ex<hal::LinkWord> emit_fbuf(proto::ILinkFrame& frame, hal::LinkWord word);

[[nodiscard]] Ex<void> emit_ar_custom(
    proto::ILinkFrame& frame,
    std::span<const hal::LinkWord> words
);

[[nodiscard]] Ex<void> emit_filter_coeff_chunk(
    proto::ILinkFrame& frame,
    std::span<const hal::LinkWord> chunk
);

enum class TableOp : std::uint8_t { GammaCurve, GammaEnable, ShadowMask, PicturePlace, kCount };

enum class TableGate : std::uint8_t { Unconditional, ReplyNonZero };

struct TableWordCount {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr bool admits(std::span<const hal::LinkWord> words) const noexcept {
        return words.size() <= v;
    }

    [[nodiscard]] constexpr bool admits(TableWordCount n) const noexcept { return n.v <= v; }

    [[nodiscard]] constexpr std::span<const hal::LinkWord> cut(
        std::span<const hal::LinkWord> rest
    ) const noexcept {
        return rest.first(std::min(rest.size(), std::size_t{v}));
    }

    template <class Record>
    [[nodiscard]] constexpr bool cuts_whole() const noexcept {
        return std::size_t{v} % std::tuple_size_v<Record> == 0;
    }

    friend constexpr bool operator==(TableWordCount, TableWordCount) = default;
};

inline constexpr TableWordCount kTableFrameWords{64};

struct TableOpRow {
    TableOp kind;
    proto::UioOp opcode;
    TableGate gate;
    TableWordCount limit;
};

inline constexpr auto kTableOps = std::to_array<TableOpRow>({
    {TableOp::GammaCurve, proto::UioOp::SetGamCurv, TableGate::Unconditional, TableWordCount{63}},
    {TableOp::GammaEnable, proto::UioOp::SetGamma, TableGate::Unconditional, TableWordCount{1}},
    {TableOp::ShadowMask, proto::UioOp::ShadowMask, TableGate::ReplyNonZero, TableWordCount{64}},
    {TableOp::PicturePlace, proto::UioOp::SetVpos, TableGate::Unconditional, TableWordCount{4}},
});
static_assert(infra::rows_are_ordinal(kTableOps));

[[nodiscard]] consteval bool table_limits_fit_the_frame() {
    for (const TableOpRow& row : kTableOps)
        if (!kTableFrameWords.admits(row.limit))
            return false;
    return true;
}

static_assert(table_limits_fit_the_frame());

[[nodiscard]] constexpr bool table_admits(
    TableOp op,
    std::span<const hal::LinkWord> words
) noexcept {
    const std::size_t k = infra::ordinal(op);
    return k < kTableOps.size() && kTableOps[k].limit.admits(words);
}

}
