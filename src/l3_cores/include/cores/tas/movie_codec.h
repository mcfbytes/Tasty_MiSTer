// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/tas/i_movie_format.h"
#include "cores/tas/i_replay_core.h"
#include "infra/seat.h"

namespace mister::cores::tas {

class MovieCodec {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    constexpr MovieCodec(const IReplayCore& replay, const IMovieFormat& grammar) noexcept
        : replay_(replay),
          grammar_(grammar) {}

    [[nodiscard]] constexpr const IReplayCore& core() const noexcept { return replay_; }

    [[nodiscard]] constexpr const IMovieFormat& format() const noexcept { return grammar_; }

private:
    const IReplayCore& replay_;
    const IMovieFormat& grammar_;
};

}
