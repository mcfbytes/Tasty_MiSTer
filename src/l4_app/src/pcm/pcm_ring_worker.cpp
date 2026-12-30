// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pcm/pcm_ring_worker.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/servant_grant.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"

namespace mister::app::pcm {

namespace {
constexpr std::size_t kAlignMask = static_cast<std::size_t>(kPcmSampleAlign) - 1u;
}

bool PcmRingWorker::take_park_ask() noexcept {
    TASTY_SEAT_BODY(PcmRingWorker);
    taken_ = park_.take();
    return taken_.has_value();
}

void PcmRingWorker::finish_park() noexcept {
    const bool spared = taken_.has_value() && ring_.has_value() && ring_stamp_.covers(taken_->gen);
    if (taken_.has_value() && (taken_->kind == PcmRelease::Source || spared)) {
        release_source_();
    } else {
        release_media_();
    }
    publish_state_();
    wires_.parked.store(true, std::memory_order_release);
    if (taken_.has_value()) {
        park_.done(*taken_);
        taken_.reset();
    }
}

void PcmRingWorker::on(const PcmCommand::Play& a) noexcept {
    apply_play_(a.track, a.loop);
}

void PcmRingWorker::on(const PcmCommand::Stop&) noexcept {
    served_.add();
    paused_ = true;
}

void PcmRingWorker::on(const PcmCommand::Resume&) noexcept {
    served_.add();
    paused_ = false;
}

void PcmRingWorker::on(const PcmCommand::AttachRing& a) noexcept {
    std::optional<PcmMedia> m = take_media_(a.lease);
    if (!m)
        return;
    if (m->ring.has_value()) {
        drop_ring_();
        rp_seen_ = infra::CellGen{};
        read_val_ = cores::PcmRingPoint{};
        ring_.swap(m->ring);
        ring_geom_ = cores::PcmRing::of_length(ring_->region().len);
        ring_stamp_ = m->stamp;
    }
    publish_state_();
}

void PcmRingWorker::on(const PcmCommand::AttachSource& a) noexcept {
    std::optional<PcmMedia> m = take_media_(a.lease);
    if (!m)
        return;
    release_source_();
    rp_seen_ = infra::CellGen{};
    read_val_ = cores::PcmRingPoint{};
    if (!m->sheet.empty() && vfs_ && m->source.declared()) {
        const cores::ServantGrant serving{.vfs = *vfs_};
        src_ = m->source.make(m->sheet.view(), serving);
    }

    if (!m->sheet.empty() && src_ == nullptr)
        sources_ended_ = sources_ended_.next();

    if (src_ != nullptr)
        wires_.parked.store(false, std::memory_order_release);
    publish_state_();
}

std::optional<PcmMedia> PcmRingWorker::take_media_(xthread::PoolSlot announced) noexcept {
    PcmFeedWires::Media::Job job = media_.take();
    if (!job) {
        wires_.misrouted.add();
        return std::nullopt;
    }
    PcmMedia media{};
    media.ring.swap(job->ring);
    media.sheet = job->sheet;
    media.source = job->source;
    media.stamp = job->stamp;
    if (job.slot() != announced) {
        wires_.misrouted.add();

        if (media.ring.has_value())
            rings_ended_ = rings_ended_.next();
        if (!media.sheet.empty())
            sources_ended_ = sources_ended_.next();
        return std::nullopt;
    }
    job.complete();
    return media;
}

void PcmRingWorker::misrouted(const PcmCommand&) noexcept {
    TASTY_SEAT_BODY(PcmRingWorker);
    wires_.misrouted.add();
}

void PcmRingWorker::fill_pass() noexcept {
    refresh_read_point_();
    fill_();
    publish_state_();
}

bool PcmRingWorker::rest() const noexcept {
    if (park_.pending())
        return false;
    if (wires_.worker_parked())
        return true;
    return wires_.read_point.generation() == rp_seen_;
}

infra::ParkTimeout PcmRingWorker::rest_ms() const noexcept {
    if (wires_.worker_parked())
        return kPcmParkedPollMs;
    return draining_ ? infra::ParkTimeout{5} : kPcmIdlePollMs;
}

void PcmRingWorker::release() noexcept {
    release_media_();
    publish_state_();
    wires_.parked.store(true, std::memory_order_release);
    if (taken_.has_value()) {
        park_.done(*taken_);
        taken_.reset();
    }
}

void PcmRingWorker::park_now() noexcept {
    TASTY_SEAT_BODY(PcmRingWorker);
    release_media_();
    publish_state_();
    wires_.parked.store(true, std::memory_order_release);
    if (taken_.has_value()) {
        park_.done(*taken_);
        taken_.reset();
    }
}

std::uint32_t PcmRingWorker::prefill_target_() const noexcept {
    std::uint64_t target = ring_geom_.bytes() / kPrefillParts;
    if (target > extent_.bytes)
        target = extent_.bytes;
    return static_cast<std::uint32_t>(target & ~static_cast<std::uint64_t>(kAlignMask));
}

void PcmRingWorker::apply_play_(svc::TrackNumber track, [[maybe_unused]] bool loop) noexcept {
    TASTY_SEAT_BODY(PcmRingWorker);

    served_.add();
    if (src_ != nullptr)
        src_->close();
    paused_ = false;
    draining_ = false;
    drained_ = false;
    primed_ = false;
    playing_ = false;
    extent_ = cores::PcmExtent{};
    position_ = {};
    wr_ = cores::PcmRingPoint{};

    if (src_ != nullptr && ring_.has_value()) {

        const Ex<cores::PcmExtent> ex = src_->open(track);
        if (ex) {
            extent_ = *ex;

            ring_->fill(infra::ByteOffset{0}, infra::ByteCount{ring_geom_.bytes()}, std::byte{0});
            ring_->publish();

            const std::uint32_t target = prefill_target_();
            std::uint32_t filled = 0;
            while (filled < target) {
                std::uint32_t chunk = target - filled;
                if (chunk > kPcmChunkBytes)
                    chunk = kPcmChunkBytes;
                const Ex<std::span<std::byte>> got = src_->read_at(
                    proto::FileSize{filled},
                    std::span<std::byte>{staging_, chunk}
                );
                if (!got || got->empty())
                    break;
                const std::size_t n = got->size() & ~kAlignMask;
                if (n == 0)
                    break;
                if (!ring_->write_at(filled, std::span<const std::byte>{staging_, n}))
                    break;
                filled += static_cast<std::uint32_t>(n);
            }
            wr_ = ring_geom_.advanced(cores::PcmRingPoint{}, filled);
            position_ = proto::FileSize{filled};
            playing_ = true;
        }
    }

    primed_ = true;
}

std::size_t PcmRingWorker::write_ring_(std::size_t n) noexcept {
    std::size_t first = ring_geom_.run_to_end(wr_);
    if (first > n)
        first = n;
    if (!ring_->write_at(wr_.offset(), std::span<const std::byte>{staging_, first}))
        return 0;
    if (n > first) {
        if (!ring_->write_at(
                cores::PcmRingPoint{}.offset(),
                std::span<const std::byte>{staging_ + first, n - first}
            )) {
            return first;
        }
    }
    return n;
}

void PcmRingWorker::refresh_read_point_() noexcept {
    const infra::CellGen g = wires_.read_point.generation();
    if (g == rp_seen_)
        return;
    const auto s = wires_.read_point.sample();
    if (!s)
        return;
    read_val_ = s.value;
    rp_seen_ = s.generation;
}

void PcmRingWorker::fill_() noexcept {
    TASTY_SEAT_BODY(PcmRingWorker);
    if (!playing_ || paused_ || src_ == nullptr || !ring_.has_value())
        return;

    const os::RawMonotonicClock::time_point now = clock_.now();
    if (draining_) {
        if (now >= drain_until_) {
            playing_ = false;
            draining_ = false;
            drained_ = true;
        }
        return;
    }

    const std::uint32_t space = ring_geom_.free_bytes({.write = wr_, .read = read_val_});
    if (space < kPcmWatermarkBytes)
        return;
    std::uint32_t to_write = space < kPcmChunkBytes ? space : kPcmChunkBytes;

    const proto::FileSize total{extent_.bytes};
    proto::FileSize remaining = total - position_;
    if (remaining == proto::FileSize{}) {
        if (extent_.loop.has_value()) {
            proto::FileSize loop_at = *extent_.loop;
            if (loop_at >= total)
                loop_at = {};
            position_ = loop_at;
            remaining = total - loop_at;
        } else {
            draining_ = true;
            drain_until_ = now + kPcmDrainMs;
            return;
        }
    }
    const std::span<std::byte> chunk = infra::affine::first(
        std::span<std::byte>{staging_, to_write},
        proto::FileSize{to_write}.min(remaining)
    );
    const std::span<std::byte> window = chunk.first(chunk.size() & ~kAlignMask);
    if (window.empty())
        return;

    const Ex<std::span<std::byte>> got = src_->read_at(position_, window);
    if (!got || got->empty())
        return;
    std::size_t n = got->size() & ~kAlignMask;
    if (n == 0)
        return;

    n = write_ring_(n);
    if (n == 0)
        return;
    wr_ = ring_geom_.advanced(wr_, n);
    position_ += proto::FileSize{n};
    wires_.passes.add();
}

void PcmRingWorker::publish_state_() noexcept {
    cores::PcmFeedState s{};
    s.write_point = wr_;
    s.playing = playing_;
    s.primed = primed_;
    s.drained = drained_;
    s.served = served_;
    s.rings_ended = rings_ended_;
    s.sources_ended = sources_ended_;
    if (s == published_ && wires_.state.generation().held())
        return;
    published_ = s;
    wires_.state.publish(s);
}

void PcmRingWorker::release_media_() noexcept {
    drop_ring_();
}

void PcmRingWorker::drop_ring_() noexcept {
    release_source_();
    if (ring_.has_value())
        rings_ended_ = rings_ended_.next();
    ring_.reset();
    ring_geom_ = cores::PcmRing{};
    ring_stamp_ = xthread::ReleaseGen::none();
}

void PcmRingWorker::release_source_() noexcept {
    if (src_ != nullptr)
        sources_ended_ = sources_ended_.next();
    src_.reset();
    reset_playback_();
}

void PcmRingWorker::reset_playback_() noexcept {
    wr_ = cores::PcmRingPoint{};
    position_ = {};
    extent_ = cores::PcmExtent{};
    playing_ = false;
    paused_ = false;
    draining_ = false;
    primed_ = false;
    drained_ = false;
}

}
