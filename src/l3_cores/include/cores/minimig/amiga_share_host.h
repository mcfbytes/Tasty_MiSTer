// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "cores/host_file_server.h"
#include "cores/minimig/amiga_dos_share.h"
#include "cores/minimig/share_request_word.h"
#include "cores/minimig/share_wire.h"
#include "cores/paged_share_host.h"
#include "cores/share_page.h"
#include "infra/byte_count.h"

namespace mister::cores::minimig {

struct AmigaSharePage {
    using Word = ShareRequestWord;

    static constexpr infra::ByteCount kPageBytes = kSharePageBytes;
    static constexpr SharePageRun kPacket{.start = kSharePacketAt, .len = kSharePacketBytes};

    static constexpr SharePageRun kHead = kPacket;

    static constexpr bool kRootAtBind = false;

    [[nodiscard]] static SharePageRun rest_of(std::span<const std::byte> packet) noexcept;

    [[nodiscard]] static std::array<SharePageRun, 3> answer_of(
        const HostFileServer<AmigaDosShare>::Answer& answer
    ) noexcept;
};

using ShareHost = PagedShareHost<AmigaDosShare, AmigaSharePage>;

}
