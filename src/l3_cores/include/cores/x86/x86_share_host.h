// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "cores/host_file_server.h"
#include "cores/paged_share_host.h"
#include "cores/share_page.h"
#include "cores/x86/dos_share.h"
#include "cores/x86/dos_share_word.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"

namespace mister::cores::x86 {

struct DosSharePage {
    using Word = DosShareWord;

    static constexpr infra::ByteCount kPageBytes{DosShare::kPageLength};

    static constexpr SharePageRun kPacket{
        .start = DosShare::kRequestAt,
        .len = infra::affine::end_of<infra::ByteOffset>(kPageBytes) - DosShare::kRequestAt
    };
    static constexpr SharePageRun kHead{
        .start = DosShare::kRequestAt,
        .len = DosShare::kHeaderSize
    };

    static constexpr bool kRootAtBind = true;

    [[nodiscard]] static SharePageRun rest_of(std::span<const std::byte> packet) noexcept;

    [[nodiscard]] static std::array<SharePageRun, 1> answer_of(
        const HostFileServer<DosShare>::Answer& answer
    ) noexcept;
};

using ShareHost = PagedShareHost<DosShare, DosSharePage>;

}
