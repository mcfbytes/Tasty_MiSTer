// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "cores/ide/ide_task_file.h"
#include "hal/types.h"
#include "infra/affine.h"
#include "proto/disk_address.h"
#include "proto/disk_poll_program.h"
#include "proto/disk_poll_step.h"
#include "proto/disk_protocol.h"
#include "proto/link/spi_fio_queue.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"
#include "proto/user_io/condition.h"
#include "proto/user_io/poll_frame_shape.h"
#include "proto/word_role.h"

namespace mister::cores::ide {

inline constexpr proto::ReplyMask kIdeChannel0Request{0x0007};
inline constexpr proto::ReplyMask kIdeChannel1Request{0x0038};
inline constexpr proto::ReplyMask kIdeRequests{0x003F};
static_assert(kIdeChannel0Request.within(kIdeRequests) && kIdeChannel1Request.within(kIdeRequests));

inline constexpr proto::DiskAddress kIdeChannel0Base{0xF000};
inline constexpr proto::DiskAddress kIdeChannel1Base{0xF100};

consteval proto::user_io::PollFrameShape ide_request_read(proto::ReplyMask lanes) {
    return proto::user_io::PollFrameShape{
        {.opcode = proto::word(proto::UioOp::DmaSdio),
         .keeps_command_reply = true,
         .kind = proto::user_io::TransferKind::AckedWord,
         .guard = {
             .condition = proto::user_io::Condition::NonZero,
             .reply = proto::ReplyIndex{},
             .mask = lanes
         }}
    };
}

consteval proto::user_io::PollFrameShape ide_task_file_read(proto::DiskAddress at) {
    return proto::user_io::PollFrameShape{
        {.opcode = proto::word(proto::UioOp::DmaRead),
         .address = at,
         .kind = proto::user_io::TransferKind::AckedWord,
         .leading = IdeTaskFile::kWords}
    };
}

consteval proto::DiskPollStep ide_request_word(proto::ReplyMask lanes) {
    return proto::DiskPollStep{
        .frame = ide_request_read(lanes),
        .word = proto::WordRole{proto::WordUse::DiskRequest, proto::DiskProtocol::Ide}
    };
}

inline constexpr proto::DiskPollStep kIdeChannel0Step{
    .frame = ide_task_file_read(kIdeChannel0Base),
    .gate = kIdeChannel0Request
};
inline constexpr proto::DiskPollStep kIdeChannel1Step{
    .frame = ide_task_file_read(kIdeChannel1Base),
    .gate = kIdeChannel1Request
};

inline constexpr auto kOneChannelIdeSteps = std::to_array<proto::DiskPollStep>({
    {.frame = ide_request_read(kIdeChannel0Request)},
    kIdeChannel0Step,
});
inline constexpr auto kOneChannelIdeWordsSteps = std::to_array<proto::DiskPollStep>({
    ide_request_word(kIdeChannel0Request),
    kIdeChannel0Step,
});
inline constexpr proto::DiskPollProgram kOneChannelIdePoll{
    kOneChannelIdeSteps,
    proto::DiskPollProgram::WordsForm{kOneChannelIdeWordsSteps}
};
inline constexpr proto::ReplyIndex kOneChannelTaskFileAt{1};

static_assert(kOneChannelTaskFileAt == proto::ReplyIndex{} + proto::ReplyCount{1});
static_assert(
    kOneChannelTaskFileAt + IdeTaskFile::kWords
    == infra::affine::end_of<proto::ReplyIndex>(kOneChannelIdePoll.kept())
);
static_assert(kOneChannelIdePoll.max_words() <= proto::link::tightest_round_budget_words());

inline constexpr auto kTwoChannelIdeSteps = std::to_array<proto::DiskPollStep>({
    {.frame = ide_request_read(kIdeRequests)},
    kIdeChannel0Step,
    kIdeChannel1Step,
});
inline constexpr auto kTwoChannelIdeWordsSteps = std::to_array<proto::DiskPollStep>({
    ide_request_word(kIdeRequests),
    kIdeChannel0Step,
    kIdeChannel1Step,
});
inline constexpr proto::DiskPollProgram kTwoChannelIdePoll{
    kTwoChannelIdeSteps,
    proto::DiskPollProgram::WordsForm{kTwoChannelIdeWordsSteps}
};

inline constexpr proto::ReplyMask kIdeCddaRequest{0x0100};
inline constexpr proto::ReplyMask kIdeAndCddaRequests{0x013F};
static_assert(
    kIdeRequests.within(kIdeAndCddaRequests)
    && kIdeCddaRequest.within(kIdeAndCddaRequests)
    && !kIdeCddaRequest.within(kIdeRequests)
);
inline constexpr auto kTwoChannelIdeCddaSteps = std::to_array<proto::DiskPollStep>({
    {.frame = ide_request_read(kIdeAndCddaRequests)},
    kIdeChannel0Step,
    kIdeChannel1Step,
});
inline constexpr auto kTwoChannelIdeCddaWordsSteps = std::to_array<proto::DiskPollStep>({
    ide_request_word(kIdeAndCddaRequests),
    kIdeChannel0Step,
    kIdeChannel1Step,
});
inline constexpr proto::DiskPollProgram kTwoChannelIdeCddaPoll{
    kTwoChannelIdeCddaSteps,
    proto::DiskPollProgram::WordsForm{kTwoChannelIdeCddaWordsSteps}
};
static_assert(
    kTwoChannelIdeCddaPoll.max_words() == kTwoChannelIdePoll.max_words()
    && kTwoChannelIdeCddaPoll.kept() == kTwoChannelIdePoll.kept()
);
inline constexpr proto::ReplyIndex kSecondChannelTaskFileAt = kOneChannelTaskFileAt
    + IdeTaskFile::kWords;

static_assert(
    kSecondChannelTaskFileAt + IdeTaskFile::kWords
    == infra::affine::end_of<proto::ReplyIndex>(kTwoChannelIdePoll.kept())
);
static_assert(kTwoChannelIdePoll.max_words() <= proto::link::tightest_round_budget_words());

}
