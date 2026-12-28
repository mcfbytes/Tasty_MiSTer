// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/x86_share_host.h"

#include <algorithm>
#include <cstdint>

#include "infra/affine.h"

namespace mister::cores::x86 {

namespace {

constexpr infra::ByteCount kWord{sizeof(std::uint32_t)};
constexpr infra::ByteCount kMostPayload{DosShare::kDataLength};
static_assert(
    kWord.divides(DosShare::kDataLength) && kWord.divides(DosShare::kDataOffset),
    "a whole-word copy of any payload ends inside the page"
);

}

SharePageRun DosSharePage::rest_of(std::span<const std::byte> packet) noexcept {
    const infra::ByteCount asked = std::min(DosShare::declared_length(packet), kMostPayload);
    return SharePageRun{.start = kHead.end(), .len = infra::affine::rounded_up_to(asked, kWord)};
}

std::array<SharePageRun, 1> DosSharePage::answer_of(
    const HostFileServer<DosShare>::Answer& answer
) noexcept {
    const infra::ByteCount bytes = DosShare::kHeaderSize + answer.length;
    return std::array{
        SharePageRun{.start = kHead.start, .len = infra::affine::rounded_up_to(bytes, kWord)}
    };
}

}
