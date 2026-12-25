// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "infra/prelude.h"
#include "proto/link_frame.h"
#include "proto/ps2_frame.h"
#include "proto/uio_opcodes.h"

namespace mister::proto {

enum class Ps2Framing : std::uint8_t { Bytes, ReplyBytes, LePairs, kCount };

struct Ps2StreamFacts {
    Ps2Stream stream;
    UioOp opcode;
    Ps2Framing framing;
};

inline constexpr auto kPs2StreamFacts = std::to_array<Ps2StreamFacts>({
    {.stream = Ps2Stream::KeyboardFrame, .opcode = UioOp::Keyboard, .framing = Ps2Framing::Bytes},
    {.stream = Ps2Stream::KeyboardReply,
     .opcode = UioOp::Keyboard,
     .framing = Ps2Framing::ReplyBytes},
    {.stream = Ps2Stream::MousePacket, .opcode = UioOp::Mouse, .framing = Ps2Framing::LePairs},
    {.stream = Ps2Stream::MouseReply, .opcode = UioOp::Mouse, .framing = Ps2Framing::ReplyBytes},
    {.stream = Ps2Stream::MouseBytes, .opcode = UioOp::Mouse, .framing = Ps2Framing::Bytes},
    {.stream = Ps2Stream::PictureKey, .opcode = UioOp::KbdOsd, .framing = Ps2Framing::Bytes},
});

consteval bool ps2_stream_facts_are_ordinal() {
    if (!infra::rows_are_ordinal(kPs2StreamFacts, &Ps2StreamFacts::stream))
        return false;
    for (const Ps2StreamFacts& row : kPs2StreamFacts)
        if (row.framing == Ps2Framing::kCount)
            return false;
    return true;
}

static_assert(
    ps2_stream_facts_are_ordinal(),
    "kPs2StreamFacts is one row per Ps2Stream, each naming its own stream"
);

[[nodiscard]] constexpr const Ps2StreamFacts& ps2_stream_facts(Ps2Stream s) noexcept {
    return kPs2StreamFacts[infra::ordinal(s)];
}

[[nodiscard]] std::size_t ps2_frame_word_count(const Ps2Frame& f) noexcept;

[[nodiscard]] hal::LinkWord ps2_frame_word(const Ps2Frame& f, std::size_t i) noexcept;

[[nodiscard]] Ex<void> write_ps2_frame(ILinkFrame& frame, const Ps2Frame& f);

}
