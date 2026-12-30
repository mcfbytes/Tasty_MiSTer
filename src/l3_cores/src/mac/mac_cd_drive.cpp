// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/mac_cd_drive.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>

#include "cores/mac/mac_cd_replies.h"
#include "cores/mac/mac_windows.h"
#include "infra/prelude.h"
#include "proto/block_geometry.h"
#include "svc/disc/track.h"

namespace mister::cores::mac {

namespace {

constexpr proto::BlockSize kBlock{proto::kDefaultBlockBytes};

enum class ReplyOp : std::uint8_t {
    Inquiry = 0x12,
    ModeSense = 0x1A,
    ReadSubChannel = 0x42,
    ReadToc = 0x43,
    SonyReadToc = 0xC1,
    SonyReadSubQ = 0xC2,
    SonyAudioStatus = 0xCC,
};

enum class OrderOp : std::uint8_t {
    ModeSelect = 0x15,
    StartStop = 0x1B,
    PreventRemoval = 0x1E,
    SetSpeed = 0xBB,
    SonyEject = 0xC0,
    SonyAudioControl = 0xCE,
    BusReset = 0xFE,
    PowerOn = 0xFF,
};

enum FrameLayout : std::size_t {
    kAudioAt = svc::disc::kRawFrameBytes,
    kHaveAt = kAudioAt + 1,
    kFlushAt = kHaveAt + 1,
    kFrameReplyBytes = kFlushAt + sizeof(std::uint32_t),
};

}

Ex<proto::FileSize> MacCdDrive::open_extent(
    proto::SlotIndex slot,
    const svc::BlockCtl::StorageOrder& order
) {
    TASTY_SEAT_BODY(MacCdDrive);
    transport_.unload();
    if (order.view().empty()) {
        image_.release(slot);
        return proto::FileSize{};
    }
    const Ex<proto::FileSize> opened = image_.open_extent(slot, order);
    if (const auto tracks = image_.tracks(); opened && tracks) {
        last_sectors_ = image_.sectors();
        transport_.load(*tracks);
    }
    return opened;
}

void MacCdDrive::release(proto::SlotIndex slot) noexcept {
    TASTY_SEAT_BODY(MacCdDrive);
    image_.release(slot);
    transport_.unload();
}

void MacCdDrive::frame_(std::span<std::byte> dst) {
    if (dst.size() < kFrameReplyBytes)
        return;
    const std::optional<proto::Lba> due = transport_.next_frame();
    if (due) {
        const auto pcm = dst.first<svc::disc::kRawFrameBytes>();
        image_.read_frame(*due, pcm);
        transport_.ports().scale(pcm);
    }
    dst[kAudioAt] = wire_byte(transport_.audio());
    dst[kHaveAt] = due ? std::byte{1} : std::byte{};
    transport_.flush().store_le32(dst.subspan<kFlushAt, sizeof(std::uint32_t)>());
}

void MacCdDrive::reply_(MacCdAsk ask, std::span<std::byte> dst) const {
    if (dst.size() < kMacCdReplyBytes)
        return;
    const auto answer = [dst](const MacCdReply& reply) {
        std::ranges::copy(reply, dst.begin());
    };
    const auto toc = transport_.toc();
    switch (static_cast<ReplyOp>(ask.op)) {
        case ReplyOp::Inquiry:
            answer(inquiry_reply());
            break;
        case ReplyOp::ModeSense:
            answer(mode_sense_reply(
                ask.a,
                (proto::Lba{} + last_sectors_).wrapping_prev(),
                transport_.ports()
            ));
            break;
        case ReplyOp::ReadToc:
            if (toc)
                answer(toc_reply(*toc, ask.a, ask.b));
            break;
        case ReplyOp::SonyReadToc:
            if (toc)
                answer(sony_toc_reply(*toc, ask.a, ask.b));
            break;
        case ReplyOp::ReadSubChannel:
            answer(sub_channel_reply(transport_.position(), ask.a, ask.b));
            break;
        case ReplyOp::SonyReadSubQ:
            answer(sony_sub_q_reply(transport_.position()));
            break;
        case ReplyOp::SonyAudioStatus:
            answer(sony_audio_status_reply(transport_.position(), ask.a));
            break;
    }
}

void MacCdDrive::order_(MacCdAsk ask, const MacCdCdb& cdb) noexcept {
    switch (static_cast<OrderOp>(ask.op)) {
        case OrderOp::PowerOn:
            transport_.reset();
            return;
        case OrderOp::BusReset:
        case OrderOp::StartStop:
        case OrderOp::SonyEject:
            transport_.halt();
            return;
        case OrderOp::PreventRemoval:
        case OrderOp::SetSpeed:
        case OrderOp::SonyAudioControl:
            return;
        case OrderOp::ModeSelect:
            transport_.command(cdb);
            return;
    }

    if (cdb.op() != MacCdPlayOp::ModeSelect)
        transport_.command(cdb);
}

Ex<infra::ByteCount> MacCdDrive::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(MacCdDrive);
    if (!kCdCommand.holds_byte(at)) {

        if (kCdData.holds_byte(at) && transport_.toc())
            transport_.halt();
        return image_.read_at(at, dst);
    }
    std::memset(dst.data(), 0, dst.size());
    const proto::Lba block = kCdCommandLba + kBlock.blocks_in(at - kCdCommand.first_byte());
    if (block == kCdFrameLba) {
        frame_(dst);
    } else if (kCdReplyLba <= block && block < kCdReplyLba + kCdAskBlocks) {
        reply_(MacCdAsk::of(block - kCdReplyLba), dst);
    }
    return infra::ByteCount{dst.size()};
}

Ex<infra::ByteCount> MacCdDrive::write_at(proto::FileOffset at, std::span<const std::byte> src) {
    TASTY_SEAT_BODY(MacCdDrive);
    if (!kCdCommand.holds_byte(at))
        return image_.write_at(at, src);
    const proto::Lba block = kCdCommandLba + kBlock.blocks_in(at - kCdCommand.first_byte());
    const std::optional<MacCdCdb> cdb = MacCdCdb::of(src);
    if (cdb && kCdOrderLba <= block && block < kCdOrderLba + kCdAskBlocks)
        order_(MacCdAsk::of(block - kCdOrderLba), *cdb);
    return infra::ByteCount{src.size()};
}

}
