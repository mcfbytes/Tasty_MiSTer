// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "cores/minimig/akiko_wire.h"
#include "cores/minimig/cd_bridge.h"
#include "cores/minimig/cd_status.h"
#include "proto/disk_poll_program.h"
#include "proto/disk_poll_step.h"
#include "proto/types.h"
#include "proto/user_io/condition.h"
#include "proto/user_io/head_lengths.h"
#include "proto/user_io/poll_frame_shape.h"

namespace mister::cores::minimig::cd_decl {

inline constexpr proto::ReplyIndex kStatusAt{0};
inline constexpr proto::ReplyIndex kSectorCounterAt{1};
inline constexpr proto::ReplyIndex kAkikoDrainAt{2};
inline constexpr proto::ReplyIndex kAkikoDrainLast{14};
inline constexpr proto::ReplyIndex kCdtvDrainAt{2};

inline constexpr proto::ReplyCount kAkikoDrainReplies{13};

inline constexpr proto::ReplyCount kCdtvRepeats{6};

inline constexpr proto::user_io::HeadLengths kDrainLengths = akiko::drain_lengths();

inline constexpr proto::user_io::PollFrameShape kStatusFrame{
    {.opcode = cd_bridge::kStatus,
     .keeps_command_reply = true,
     .guard = {
         .condition = proto::user_io::Condition::NonZero,
         .reply = proto::ReplyIndex{},
         .mask = CdStatus::kDrives
     }}
};

inline constexpr proto::user_io::PollFrameShape kAkikoDrainFrame{
    {.opcode = cd_bridge::kRead,
     .address = cd_bridge::kAkikoCommand,
     .kind = proto::user_io::TransferKind::AckedByte,
     .leading = proto::ReplyCount{1},
     .head_lengths = kDrainLengths}
};

inline constexpr proto::user_io::PollFrameShape kSectorCounterFrame{
    {.opcode = cd_bridge::kRead,
     .address = cd_bridge::kAkikoSector,
     .kind = proto::user_io::TransferKind::AckedWord,
     .leading = proto::ReplyCount{1}}
};

inline constexpr proto::user_io::PollFrameShape kCdtvDrainFrame{
    {.opcode = cd_bridge::kRead,
     .address = cd_bridge::kCdtvCommand,
     .kind = proto::user_io::TransferKind::AckedByte,
     .leading = proto::ReplyCount{1}}
};

inline constexpr auto kCdPollSteps = std::to_array<proto::DiskPollStep>({
    {.frame = kStatusFrame},
    {.frame = kSectorCounterFrame, .gate = CdStatus::kAkikoSectorRequest},
    {.frame = kAkikoDrainFrame, .gate = CdStatus::kAkikoRequest, .pops = true},
    {.frame = kCdtvDrainFrame,
     .gate = CdStatus::kCdtvRequest,
     .pops = true,
     .repeats = kCdtvRepeats,
     .alternate = true},
});
inline constexpr proto::DiskPollProgram kCdPoll{kCdPollSteps};

static_assert(kCdPoll.kept() == proto::ReplyCount{15});

static_assert(
    proto::DiskPollProgram::windows_after_first(
        kCdPollSteps,
        infra::affine::end_of<proto::DiskStepIndex>(proto::DiskStepCount::of(kCdPollSteps)).prior()
    )
    == kCdtvRepeats
);
static_assert(kCdPoll.max_words() == proto::FioWordCount{55});
static_assert(kAkikoDrainFrame.kept() == kAkikoDrainReplies);
static_assert(
    kStatusFrame.kept() == proto::ReplyCount{1}
    && kSectorCounterFrame.kept() == proto::ReplyCount{1}
    && kCdtvDrainFrame.kept() == proto::ReplyCount{1}
);

}
