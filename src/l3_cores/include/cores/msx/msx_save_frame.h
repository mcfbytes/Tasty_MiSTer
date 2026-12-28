// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/save_owners.h"
#include "hal/types.h"
#include "infra/byte_count.h"
#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/listed_enum.h"
#include "proto/block_geometry.h"
#include "proto/mailbox_bus.h"
#include "proto/mailbox_programme.h"
#include "proto/mailbox_select.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"
#include "proto/user_io/condition.h"
#include "proto/user_io/poll_frame.h"
#include "proto/user_io/poll_frame_shape.h"

namespace mister::cores::msx {

inline constexpr proto::ReplyIndex kMarkReply{0};
inline constexpr proto::ReplyIndex kHeadReply{1};
inline constexpr hal::LinkWord kRecordMark{0x4E56};

inline constexpr proto::user_io::PollFrameShape kInfoFrame{
    {.opcode = proto::word(proto::UioOp::NvramInfo),
     .kind = proto::user_io::TransferKind::AckedWord,
     .leading = proto::ReplyCount{2},
     .guard = {
         .condition = proto::user_io::Condition::MaskedChangedSinceLast,
         .reply = kHeadReply,
         .mask = proto::ReplyMask{0xFFFF}
     }}
};

inline constexpr auto kMsxSelects = std::to_array<proto::MailboxSelect>({{.shape = kInfoFrame}});
inline constexpr proto::MailboxProgramme kMsxMailbox{kMsxSelects};

inline constexpr std::size_t kOwnerBytes = 40;
inline constexpr std::size_t kOwnersBytes = SaveOwners::kCount * kOwnerBytes;

inline constexpr proto::MailboxBusLen kOwnersLen = proto::MailboxBusLen::packed(
    infra::ByteCount{kOwnersBytes}
);

[[nodiscard]] constexpr std::optional<SaveOwnersGen> head_of(
    const proto::user_io::PollFrame& frame
) noexcept {
    if (frame.kept != kInfoFrame.kept() || frame.replies[kMarkReply] != kRecordMark)
        return std::nullopt;
    const hal::LinkWord head = frame.replies[kHeadReply];
    if (head.low_byte() != SaveOwners::kCount)
        return std::nullopt;
    return SaveOwnersGen::of_head(head);
}

[[nodiscard]] constexpr SaveOwnerKind owner_kind_of(std::uint8_t wire) noexcept {
    constexpr std::array kListed{SaveOwnerKind::Machine, SaveOwnerKind::Rom, SaveOwnerKind::Cart};
    return infra::listed_enum_of(kListed, wire).value_or(SaveOwnerKind::None);
}

[[nodiscard]] inline SaveOwner owner_of(std::span<const std::byte, kOwnerBytes> b) noexcept {
    const hal::LinkWord head = hal::LinkWord::load_le(b.first<2>());
    const proto::SlotIndex slot{head.high_byte()};
    SaveOwner owner{
        .kind = owner_kind_of(head.low_byte()),
        .crc = svc::Crc32{infra::load_le<std::uint32_t>(b.subspan<4, 4>())}
    };
    if (slot.below<proto::kAnnounceableSlots>())
        owner.slot = slot;
    owner.id.assign(infra::text_until_nul(b.last<SaveOwner::kIdChars>()));
    return owner;
}

[[nodiscard]] inline SaveOwners owners_of(
    SaveOwnersGen gen,
    std::span<const std::byte, kOwnersBytes> b
) noexcept {
    return SaveOwners{
        .gen = gen,
        .owners = {
            {owner_of(b.subspan<0, kOwnerBytes>()),
             owner_of(b.subspan<kOwnerBytes, kOwnerBytes>()),
             owner_of(b.subspan<2 * kOwnerBytes, kOwnerBytes>())}
        }
    };
}

}
