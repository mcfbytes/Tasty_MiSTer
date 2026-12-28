// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_frame_counter.h"

#include "infra/prelude.h"
#include "proto/link/link.h"

namespace mister::app {

void CoreFrameCounter::sample_demand_() noexcept {
    if (!w_.demand)
        return;
    FrameDemand d{};

    if (!demand_seen_.take_if_changed(*w_.demand, d))
        return;
    if (!d.on)
        based_ = false;
    demand_ = d;
}

Ex<proto::FrameCount> CoreFrameCounter::read(hal::ISpiTransport& link) noexcept {
    TASTY_SEAT_BODY(CoreFrameCounter);
    proto::link::Link view{link};
    const auto r = counter_.read(view);
    if (!r)
        return r;
    read_this_round_ = true;
    const os::RawMonotonicClock::time_point now = w_.clock.now();
    const std::int64_t now_ns = os::since_boot(now).count();
    if (!r->supported) {
        if (rec_.supported)
            dirty_ = true;
        rec_.supported = false;
        based_ = false;
        return r;
    }
    if (!based_ || !rec_.supported || now - last_read_at_ > kRebaseNs) {
        rec_.core_frame = r->count;
        rec_.edge_ns = now_ns;
        rec_.epoch = rec_.epoch.next();
        rec_.supported = true;
        based_ = true;
        dirty_ = true;
    } else if (const auto d = static_cast<std::uint8_t>(r->count - last_raw_); d != 0) {
        rec_.core_frame += d;
        rec_.edge_ns = now_ns;
        dirty_ = true;
    }
    last_raw_ = r->count;
    last_read_at_ = now;
    return r;
}

void CoreFrameCounter::settle(
    hal::ISpiTransport& link,
    bool ready,
    CoreEdgeSeq core_seq,
    MoviePosition movie_frame
) noexcept {
    TASTY_SEAT_BODY(CoreFrameCounter);
    sample_demand_();

    if (core_seq != rec_.core_seq) {
        rec_.core_seq = core_seq;
        based_ = false;
        dirty_ = true;
    }
    if (demanded() && ready && !read_this_round_) {
        (void)read(link);
        round_words_.charge(proto::link::FrameCounterRead::kReadWords);
    }
    read_this_round_ = false;
    if (!demanded())
        return;
    if (movie_frame != rec_.movie_frame.value_or(kNoMovieFrame)) {
        rec_.movie_frame = movie_frame;
        dirty_ = true;
    }
    if (dirty_ && w_.out)
        w_.out->publish(rec_);
    dirty_ = false;
}

}
