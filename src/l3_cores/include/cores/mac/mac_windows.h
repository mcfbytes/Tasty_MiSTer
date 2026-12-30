// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "cores/mac/blue_scsi_wire.h"
#include "proto/block_geometry.h"
#include "proto/lba_window_row.h"
#include "proto/types.h"
#include "svc/disc/track.h"

namespace mister::cores::mac {

inline constexpr proto::SlotIndex kToolboxSlot{3};
inline constexpr proto::SlotIndex kCdSlot{4};
inline constexpr proto::SlotIndex kChangerSlot{5};

inline constexpr proto::Lba kCdAudioLba{0x40000000u};
inline constexpr proto::Lba kCdCommandLba{0x7C000000u};
inline constexpr proto::Lba kCdTocLba{0x7FFF0000u};

inline constexpr proto::Lba kCdFrameLba{kCdCommandLba};
inline constexpr proto::Lba kCdOrderLba{0x7D000000u};
inline constexpr proto::Lba kCdReplyLba{0x7E000000u};
inline constexpr proto::BlockCount kCdAskBlocks{0x01000000u};

inline constexpr proto::LbaWindowRow kCdData{
    .slot = kCdSlot,
    .first = proto::Lba{},
    .blocks = kCdAudioLba - proto::Lba{},
    .shape = proto::WindowShape::Data,
    .policy = proto::WindowPolicy::Image
};

inline constexpr proto::LbaWindowRow kCdAudio{
    .slot = kCdSlot,
    .first = kCdAudioLba,
    .blocks = kCdCommandLba - kCdAudioLba,
    .block_size = proto::BlockSize{svc::disc::kRawFrameBytes},
    .shape = proto::WindowShape::Frame,
    .policy = proto::WindowPolicy::Extentless
};

inline constexpr proto::LbaWindowRow kCdCommand{
    .slot = kCdSlot,
    .first = kCdCommandLba,
    .blocks = kCdTocLba - kCdCommandLba,
    .shape = proto::WindowShape::Command,
    .policy = proto::WindowPolicy::Live
};
inline constexpr proto::LbaWindowRow kCdToc{
    .slot = kCdSlot,
    .first = kCdTocLba,
    .blocks = proto::BlockCount{2},
    .shape = proto::WindowShape::Blob,
    .policy = proto::WindowPolicy::Extentless
};

inline constexpr proto::BlockCount kRpcBlocks{1 + kBlueScsiReplyBlocks};
inline constexpr proto::LbaWindowRow kToolboxRpc{
    .slot = kToolboxSlot,
    .first = proto::Lba{},
    .blocks = kRpcBlocks,
    .shape = proto::WindowShape::Rpc,
    .policy = proto::WindowPolicy::Extentless
};
inline constexpr proto::LbaWindowRow kChangerRpc{
    .slot = kChangerSlot,
    .first = proto::Lba{},
    .blocks = kRpcBlocks,
    .shape = proto::WindowShape::Rpc,
    .policy = proto::WindowPolicy::Extentless
};

inline constexpr auto kMacWindows = std::to_array<proto::LbaWindowRow>(
    {kToolboxRpc, kCdData, kCdAudio, kCdToc, kChangerRpc}
);
static_assert(proto::lba_windows_joined(kMacWindows));

inline constexpr auto kMacCommandWindows = std::to_array<proto::LbaWindowRow>(
    {kToolboxRpc, kCdData, kCdAudio, kCdCommand, kCdToc, kChangerRpc}
);
static_assert(proto::lba_windows_joined(kMacCommandWindows));

inline constexpr auto kMacCdWindows = std::to_array<proto::LbaWindowRow>(
    {kCdData, kCdAudio, kCdToc}
);
static_assert(proto::lba_windows_joined(kMacCdWindows));

}
