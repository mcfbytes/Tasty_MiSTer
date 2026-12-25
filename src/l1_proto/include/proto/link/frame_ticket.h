// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>

namespace mister::proto::link {

struct FrameTicket {
    std::uint64_t v = 0;

    [[nodiscard]] constexpr FrameTicket next() const noexcept { return FrameTicket{v + 1}; }

    [[nodiscard]] constexpr bool names_frame() const noexcept { return *this != FrameTicket{}; }

    friend constexpr bool operator==(FrameTicket, FrameTicket) = default;
    friend constexpr auto operator<=>(FrameTicket, FrameTicket) = default;
};

enum class FramePlay : std::uint8_t { Waiting, Played, Abandoned };

}
