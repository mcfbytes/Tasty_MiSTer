// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/amiga_share_host.h"

#include <algorithm>
#include <variant>

#include "cores/minimig/share_packet.h"
#include "cores/minimig/share_reply.h"
#include "cores/minimig/share_word.h"
#include "infra/affine.h"
#include "infra/byte_offset.h"

namespace mister::cores::minimig {

namespace {

[[nodiscard]] constexpr infra::ByteOffset in_page(infra::ByteOffset at) noexcept {
    return kSharePacketAt + (at - infra::ByteOffset{});
}

[[nodiscard]] SharePageRun read_bytes(const ShareReply& reply) noexcept {
    const auto* count = std::get_if<ShareReply::Count>(&reply.body);
    if (count == nullptr || reply.action != ShareAction::Read)
        return {};
    return SharePageRun{.start = kShareDataAt, .len = ShareWord::of(count->bytes).length()};
}

[[nodiscard]] SharePageRun terminator_byte(const ShareReply& reply) noexcept {
    if (!reply.terminator)
        return {};
    return SharePageRun{.start = in_page(*reply.terminator), .len = infra::ByteCount{1}};
}

}

SharePageRun AmigaSharePage::rest_of(std::span<const std::byte> packet) noexcept {
    if (ShareWord::load(packet, kTypeAt).action() != ShareAction::Write)
        return {};
    const infra::ByteCount asked = std::min(
        ShareWord::load(packet, kThirdAt).length(),
        kShareDataBytes
    );
    return SharePageRun{.start = kShareDataAt, .len = infra::affine::rounded_up_to(asked, kWord)};
}

std::array<SharePageRun, 3> AmigaSharePage::answer_of(
    const HostFileServer<AmigaDosShare>::Answer& answer
) noexcept {
    const ShareReply& reply = answer.reply;
    const SharePageRun own{.start = in_page(kSuccessAt), .len = reply.end() - kSuccessAt};
    return std::array{read_bytes(reply), terminator_byte(reply), own};
}

}
