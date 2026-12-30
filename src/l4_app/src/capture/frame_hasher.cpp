// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/capture/frame_hasher.h"

#include <algorithm>

#include "app/log_clock.h"
#include "app/capture/raw_frame_dispatch.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "svc/crc32_accumulator.h"
#include "svc/types.h"

namespace mister::app::capture {

svc::Crc32 FrameHasher::hash_rows(PicturePixels width, const RgbRows& rgb) noexcept {
    svc::Crc32AccumulatorT<seat_owner::Encode> crc;
    if (rgb.bytes.empty())
        return crc.value();
    const RowBytes row = rgb_row_of(width);
    rgb.each_row(row, [&](std::span<const std::byte> line) { crc.extend(line); });
    return crc.value();
}

bool FrameHasher::idle() const noexcept {

    return job_ || drained();
}

bool FrameHasher::drained() const noexcept {
    return !job_ && w_.channel.outbound() == 0;
}

infra::ParkTimeout FrameHasher::park_ms() const noexcept {
    if (job_)
        return kHeldPollMs;
    return w_.video.park_ms();
}

void FrameHasher::release() noexcept {
    job_ = RawFrameChannel::Job{};
    w_.video.release();
}

bool FrameHasher::push_(const SidecarMsg& m) noexcept {
    if (w_.out.push(m))
        return true;
    st_.ring_full.add();
    dirty_ = true;
    return false;
}

bool FrameHasher::push_row_(const SidecarMsg::Row& row, ControlGeneration gen) noexcept {
    if (!push_(infra::make<SidecarMsg>(row, SidecarMsg::Head{gen})))
        return false;
    st_.rows.add();
    return true;
}

template <class A>
bool FrameHasher::chunk_(
    const A& s,
    const RgbRows& rgb,
    ControlGeneration gen,
    bool real,
    SidecarMsg::Row& row
) noexcept {
    if (!chunked_) {
        if (!w_.video.chunk(
                s,
                rgb,
                gen,
                real,
                row.stamp.core_frame,
                row.stamp.movie_frame.value_or(kNoMovieFrame)
            ))
            return false;
        chunked_ = true;
    }
    row.place = w_.video.place();
    return true;
}

template <class A>
bool FrameHasher::emit_runs_(const A& s, const RgbRows& rgb, ControlGeneration gen) noexcept {
    SidecarMsg::Row row{};
    row.width = s.width;
    row.height = s.picture.rows;
    std::uint32_t k = 0;
    for (std::uint8_t r = 0; r < s.runs; ++r) {
        const FrameStampRun& run = s.run[r];
        for (CoreFrameCount i{}; i < run.count; i += CoreFrameCount{1}, ++k) {
            if (k < next_)
                continue;
            row.hash = prev_hash_;
            row.stamp = run.stamp_at(i);
            if (s.stamp.movie_frame.has_value() && *s.stamp.movie_frame >= MoviePosition{}) {
                const WideMovieFrame mf = wide_frame(*s.stamp.movie_frame)
                    - (s.stamp.core_frame - row.stamp.core_frame).movie_span();
                row.stamp.movie_frame = std::max(mf, kNoWideMovieFrame).narrowed();
            }
            if (!chunk_(s, rgb, gen, false, row) || !push_row_(row, gen))
                return false;
            ++next_;
            chunked_ = false;
        }
    }
    return true;
}

bool FrameHasher::on(
    const RawFrameSlot::Frame& s,
    ControlGeneration head,
    std::span<const std::byte> stripe
) noexcept {
    const RgbRows rgb = s.picture.in(stripe);
    if (!emit_runs_(s, rgb, head))
        return false;
    const bool real = s.stamp.dup == DupReason::None && !rgb.bytes.empty();
    if (real && !hashed_) {
        const auto t0 = w_.clock.now();
        cur_hash_ = hash_rows(s.width, rgb);
        hashed_ = true;
        st_.frames.add();
        st_.hash_us.note(us_of(w_.clock.now() - t0));
    }
    SidecarMsg::Row row{};
    row.width = s.width;
    row.height = s.picture.rows;
    row.hash = real ? cur_hash_ : prev_hash_;
    row.stamp = s.stamp;
    if (!chunk_(s, rgb, head, real, row) || !push_row_(row, head))
        return false;

    if (w_.video.place().shows_hash())
        prev_hash_ = row.hash;
    return true;
}

bool FrameHasher::on(
    const RawFrameSlot::Open& s,
    ControlGeneration head,
    std::span<const std::byte>
) noexcept {
    if (!chunked_) {
        if (!w_.video.open(s, head))
            return false;
    }
    chunked_ = true;
    prev_hash_ = {};
    return push_(infra::make<SidecarMsg>(SidecarMsg::Open{.path = s.path}, SidecarMsg::Head{head}));
}

bool FrameHasher::on(
    const RawFrameSlot::Close& s,
    ControlGeneration head,
    std::span<const std::byte>
) noexcept {
    if (!emit_runs_(s, s.picture.in({}), head))
        return false;
    if (!chunked_) {
        if (!w_.video.close(s, head))
            return false;
    }
    chunked_ = true;
    return push_(infra::make<SidecarMsg>(SidecarMsg::Close{}, SidecarMsg::Head{head}));
}

bool FrameHasher::misrouted(const RawFrameSlot&, std::span<const std::byte>) noexcept {
    TASTY_SEAT_BODY(FrameHasher);
    return true;
}

bool FrameHasher::emit_() noexcept {
    return infra::dispatch<RawFrameRoutes>(*job_, *this, w_.slab.bytes(job_));
}

void FrameHasher::serve() noexcept {
    TASTY_SEAT_BODY(FrameHasher);
    w_.video.tend();
    for (unsigned n = 0; n < kJobsPerPass; ++n) {
        if (!job_) {
            job_ = w_.channel.take();
            next_ = 0;
            hashed_ = false;
            chunked_ = false;
        }
        if (!job_)
            break;
        const bool done = emit_();
        if (!done) {
            w_.video.note_held();
            break;
        }
        job_.complete();
        job_ = RawFrameChannel::Job{};
        dirty_ = true;
    }
    if (w_.video.take_dirty()) {
        st_.video = w_.video.counts();
        dirty_ = true;
    }
    if (dirty_)
        w_.status.publish(st_);
    dirty_ = false;
}

}
