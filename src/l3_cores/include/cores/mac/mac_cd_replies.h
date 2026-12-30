// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>

#include "cores/mac/mac_cd_ports.h"
#include "cores/mac/mac_cd_state.h"
#include "cores/mac/mac_cd_toc.h"
#include "proto/types.h"

namespace mister::cores::mac {

inline constexpr std::size_t kMacCdReplyBytes = 512;
using MacCdReply = std::array<std::byte, kMacCdReplyBytes>;

[[nodiscard]] MacCdReply inquiry_reply() noexcept;

[[nodiscard]] MacCdReply mode_sense_reply(
    std::byte page,
    proto::Lba last_sector,
    const MacCdPorts& ports
) noexcept;

[[nodiscard]] MacCdReply toc_reply(const MacCdToc& toc, std::byte format, std::byte first) noexcept;

[[nodiscard]] MacCdReply sony_toc_reply(
    const MacCdToc& toc,
    std::byte format,
    std::byte track
) noexcept;

[[nodiscard]] MacCdReply sub_channel_reply(
    const MacCdPosition& at,
    std::byte format,
    std::byte track
) noexcept;
[[nodiscard]] MacCdReply sony_sub_q_reply(const MacCdPosition& at) noexcept;

[[nodiscard]] MacCdReply sony_audio_status_reply(const MacCdPosition& at, std::byte form) noexcept;

[[nodiscard]] constexpr std::byte wire_byte(MacCdAudio audio) noexcept {
    return static_cast<std::byte>(audio);
}

}
