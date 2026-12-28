// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "cores/load_progress.h"
#include "cores/progress.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::cores {

[[nodiscard]] constexpr proto::FileSize progress_step_bytes(proto::FileSize total) noexcept {
    const proto::FileSize each{total.file_word<std::uint64_t>() / kProgressSteps};
    return each.empty() ? proto::FileSize{1} : each;
}

class ProgressTicker {
    TASTY_SEAT_RESIDENT(RT);

public:
    void bind(infra::OptRef<ILoadProgress> sink) noexcept { sink_ = sink; }

    void begin(proto::link::Wire& wire, proto::FileSize total) noexcept {
        step_ = 0;
        per_step_ = progress_step_bytes(total);
        next_at_ = per_step_;
        if (sink_)
            sink_->on_load_progress(wire, Progress{});
    }

    void advance(proto::link::Wire& wire, proto::FileSize done) noexcept {
        if (!sink_ || done < next_at_ || step_ >= kProgressSteps)
            return;
        std::uint16_t reached = step_;
        while (reached < kProgressSteps && done >= per_step_ * std::uint64_t{reached + 1u})
            ++reached;
        if (reached <= step_)
            return;
        step_ = reached;
        next_at_ = per_step_ * std::uint64_t{reached + 1u};
        sink_->on_load_progress(wire, Progress{.done = step_, .total = kProgressSteps});
    }

    void finish(proto::link::Wire& wire) noexcept {
        if (sink_)
            sink_->on_load_progress(wire, Progress{});
    }

private:
    infra::OptRef<ILoadProgress> sink_{};
    proto::FileSize per_step_{1};
    proto::FileSize next_at_{};
    std::uint16_t step_ = 0;
};

}
