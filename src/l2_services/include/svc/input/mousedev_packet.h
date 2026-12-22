// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/byte_count.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::svc::input {

struct MousedevPacket {
    static constexpr infra::ByteCount kWhole{4};
    static constexpr infra::ByteCount kPs2{3};
    using Bytes = std::array<std::byte, kWhole.size()>;

    MouseMotion motion{};
    proto::MouseButtons buttons{};

    [[nodiscard]] static constexpr MousedevPacket of(
        std::span<const std::byte, kWhole.size()> b
    ) noexcept {
        constexpr std::byte kXSign{0x10};
        constexpr std::byte kYSign{0x20};
        const auto [flags, x, y, wheel] = Bytes{b[0], b[1], b[2], b[3]};

        const auto axis = [](std::byte low, bool negative) {
            constexpr int kSignExtend = -256;
            return (negative ? kSignExtend : 0) | std::to_integer<int>(low);
        };
        return MousedevPacket{
            .motion =
                {.dx = axis(x, (flags & kXSign) != std::byte{}),
                 .dy = -axis(y, (flags & kYSign) != std::byte{}),
                 .wheel = std::bit_cast<std::int8_t>(wheel)},
            .buttons = proto::MouseButtons::of_ps2_flags(flags)
        };
    }

    friend constexpr bool operator==(const MousedevPacket&, const MousedevPacket&) = default;
};

static_assert(
    MousedevPacket::of(
        std::array{std::byte{0x38}, std::byte{0xFF}, std::byte{0x01}, std::byte{0xFE}}
    )
        .motion
    == MouseMotion{-1, 255, -2}
);

}
