// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/woz_bits.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/span_cut.h"
#include "proto/types.h"

namespace mister::svc::woz {
namespace {

using infra::affine::first;
using infra::affine::from;

struct ReadLatch {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr ReadLatch shifted_in(bool bit) const noexcept {
        return ReadLatch{static_cast<std::uint8_t>((v << 1) | (bit ? 1u : 0u))};
    }

    [[nodiscard]] constexpr bool full() const noexcept {
        constexpr std::uint8_t kLatched = 0x80;
        return (v & kLatched) != 0;
    }

    [[nodiscard]] constexpr std::byte byte() const noexcept { return std::byte{v}; }
};

}

std::optional<TrackBits> TrackBits::of(Bytes file, TrackSlot slot) noexcept {
    const std::optional<Bytes> trks = find_chunk(file, kTrks);
    if (!trks)
        return std::nullopt;
    const std::optional<TrackEntry> entry = track_entry(*trks, slot);
    if (!entry || entry->bits.empty())
        return std::nullopt;
    const proto::FileOffset start = kBlock.position_of(entry->start);
    const proto::FileSize room = kBlock.bytes_of(entry->blocks);
    if (start + room > proto::kFileStart + proto::FileSize::of(file))
        return std::nullopt;
    if (entry->bits.bytes_covering() > room)
        return std::nullopt;
    return TrackBits{first(from(file, start), room), entry->bits};
}

infra::ByteCount TrackBits::frame(std::span<std::byte> out) const noexcept {
    std::size_t n = 0;
    ReadLatch latch{};

    for (const BitCount end : std::array{count_, std::min(count_, kWrapBits)}) {
        for (BitCount i{}; i < end; i = i + BitCount{1}) {
            latch = latch.shifted_in(i.bit_in(stream_));
            if (!latch.full())
                continue;
            if (n < out.size())
                out[n++] = latch.byte();
            latch = ReadLatch{};
        }
    }
    return infra::ByteCount{n};
}

}
