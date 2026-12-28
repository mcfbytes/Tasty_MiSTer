// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"
#include "os/net_interface.h"

namespace mister::os {

class FrameSocket {
    TASTY_SEAT_EXEMPT(component);

public:
    enum class Listening : std::uint8_t { OwnAddress, Promiscuous };

    [[nodiscard]] static Ex<FrameSocket> open_packet(
        NetInterface::Index on,
        Listening listening
    ) noexcept;

    [[nodiscard]] static Ex<FrameSocket> open_tap(std::string_view name) noexcept;

    void send(std::span<const std::byte> frame) const noexcept;

    [[nodiscard]] std::span<std::byte> receive(std::span<std::byte> into) const noexcept;

    void filter(std::optional<MacOctets> station) const noexcept;

private:
    enum class Kind : std::uint8_t { Packet, Tap };

    FrameSocket(infra::UniqueFd fd, Kind kind) noexcept : fd_(std::move(fd)), kind_(kind) {}

    infra::UniqueFd fd_;
    Kind kind_;
};

}
