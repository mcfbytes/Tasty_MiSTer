// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/filter.h>
#include <linux/if_packet.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/endian.h"
#include "os/net_interface.h"

namespace mister::os::detail {

[[nodiscard]] inline std::array<::sock_filter, 11> station_filter(MacOctets station) noexcept {
    constexpr std::uint32_t kPacketType = static_cast<std::uint32_t>(SKF_AD_OFF + SKF_AD_PKTTYPE);
    constexpr std::uint32_t kDstHead = 0;
    constexpr std::uint32_t kDstTail = sizeof(std::uint32_t);
    constexpr std::uint32_t kAllOnesHead = 0xFFFF'FFFF;
    constexpr std::uint32_t kAllOnesTail = 0xFFFF;
    constexpr std::uint32_t kWholeFrame = 0xFFFF'FFFF;
    constexpr std::uint32_t kNoFrame = 0;
    constexpr std::uint8_t kNext = 0;
    constexpr std::uint8_t kOutgoingToDrop = 8;
    constexpr std::uint8_t kHeadNotOnesToUnicast = 2;
    constexpr std::uint8_t kBroadcastToAccept = 3;
    constexpr std::uint8_t kTailNotOnesToDrop = 4;
    constexpr std::uint8_t kHeadNotOursToDrop = 3;
    constexpr std::uint8_t kTailNotOursToDrop = 1;
    constexpr std::uint16_t kLoadByte = BPF_LD | BPF_B | BPF_ABS;
    constexpr std::uint16_t kLoadWord = BPF_LD | BPF_W | BPF_ABS;
    constexpr std::uint16_t kLoadHalf = BPF_LD | BPF_H | BPF_ABS;
    constexpr std::uint16_t kJumpEq = BPF_JMP | BPF_JEQ | BPF_K;
    constexpr std::uint16_t kReturn = BPF_RET | BPF_K;
    const std::span<const std::byte> m(station);
    const std::uint32_t head = infra::load_be<std::uint32_t>(m.first<sizeof(std::uint32_t)>());
    const std::uint32_t tail = infra::load_be<std::uint16_t>(
        m.subspan<sizeof(std::uint32_t), sizeof(std::uint16_t)>()
    );
    return std::array{
        ::sock_filter{.code = kLoadByte, .jt = kNext, .jf = kNext, .k = kPacketType},
        ::sock_filter{.code = kJumpEq, .jt = kOutgoingToDrop, .jf = kNext, .k = PACKET_OUTGOING},
        ::sock_filter{.code = kLoadWord, .jt = kNext, .jf = kNext, .k = kDstHead},
        ::sock_filter{.code = kJumpEq, .jt = kNext, .jf = kHeadNotOnesToUnicast, .k = kAllOnesHead},
        ::sock_filter{.code = kLoadHalf, .jt = kNext, .jf = kNext, .k = kDstTail},
        ::sock_filter{
            .code = kJumpEq,
            .jt = kBroadcastToAccept,
            .jf = kTailNotOnesToDrop,
            .k = kAllOnesTail
        },
        ::sock_filter{.code = kJumpEq, .jt = kNext, .jf = kHeadNotOursToDrop, .k = head},
        ::sock_filter{.code = kLoadHalf, .jt = kNext, .jf = kNext, .k = kDstTail},
        ::sock_filter{.code = kJumpEq, .jt = kNext, .jf = kTailNotOursToDrop, .k = tail},
        ::sock_filter{.code = kReturn, .jt = kNext, .jf = kNext, .k = kWholeFrame},
        ::sock_filter{.code = kReturn, .jt = kNext, .jf = kNext, .k = kNoFrame},
    };
}

}
