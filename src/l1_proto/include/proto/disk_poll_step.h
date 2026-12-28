// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "proto/types.h"
#include "proto/user_io/poll_frame_shape.h"
#include "proto/word_role.h"

namespace mister::proto {

inline constexpr ReplyCount kWordStepReplies{2};

struct DiskPollStep {
    user_io::PollFrameShape frame;

    ReplyMask gate{};

    std::optional<WordRole> word{};

    bool pops = false;

    ReplyCount repeats{};

    bool alternate = false;

    bool reads_twice = false;
};

}
