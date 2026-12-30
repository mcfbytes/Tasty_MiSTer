// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "app/pcm/pcm_command.h"
#include "app/pcm/pcm_feed_wires.h"
#include "app/pcm/pcm_media.h"
#include "cores/pcm_feed_state.h"
#include "cores/pcm_ring.h"
#include "cores/pcm_source.h"
#include "hal/fpga_memory.h"
#include "hal/thread_map.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/pool_slot.h"
#include "infra/xthread/release_gen.h"
#include "infra/xthread/telemetry.h"
#include "os/clock.h"
#include "proto/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app::pcm {

inline constexpr std::uint32_t kPcmWatermarkBytes = 1024;
inline constexpr std::uint32_t kPcmChunkBytes = 8192;
inline constexpr std::uint32_t kPcmSampleAlign = 4;

inline constexpr std::chrono::milliseconds kPcmDrainMs{500};

inline constexpr infra::ParkTimeout kPcmIdlePollMs{100};

inline constexpr infra::ParkTimeout kPcmParkedPollMs = infra::kForever;
static_assert(
    kPcmParkedPollMs == infra::kForever,
    "A parked worker owns no ring and no source, so its main blocks "
    "INDEFINITELY: every waker of one (the stop, request_park, "
    "ready_for_source, set_sheet) is seen by rest() or the stop fd, and a timeout here "
    "would wake an idle FIFO-22 seat ten times a second forever."
);

class PcmRingWorker {
    TASTY_SEAT_RESIDENT(Pcm);

public:
    PcmRingWorker(
        PcmFeedWires& wires,
        const os::IClock& clock,
        infra::OptRef<const svc::Vfs> vfs
    ) noexcept
        : wires_(wires),
          clock_(clock),
          vfs_(vfs),
          park_(wires.latch.worker()),
          media_(wires.media.worker()) {}

    PcmRingWorker(const PcmRingWorker&) = delete;
    PcmRingWorker& operator=(const PcmRingWorker&) = delete;

    [[nodiscard]] bool take_park_ask() noexcept;

    void finish_park() noexcept;

    void on(const PcmCommand::Play& a) noexcept;
    void on(const PcmCommand::Stop& a) noexcept;
    void on(const PcmCommand::Resume& a) noexcept;

    void on(const PcmCommand::AttachRing& a) noexcept;
    void on(const PcmCommand::AttachSource& a) noexcept;
    void misrouted(const PcmCommand& c) noexcept;

    void fill_pass() noexcept;

    [[nodiscard]] bool rest() const noexcept;
    [[nodiscard]] infra::ParkTimeout rest_ms() const noexcept;

    void release() noexcept;

    void park_now() noexcept;

private:
    [[nodiscard]] std::optional<PcmMedia> take_media_(xthread::PoolSlot announced) noexcept;

    static constexpr std::uint32_t kPrefillParts = 2;
    void refresh_read_point_() noexcept;
    void apply_play_(svc::TrackNumber track, bool loop) noexcept;
    void fill_() noexcept;
    void release_media_() noexcept;
    void drop_ring_() noexcept;
    void release_source_() noexcept;
    void reset_playback_() noexcept;
    void publish_state_() noexcept;
    [[nodiscard]] std::uint32_t prefill_target_() const noexcept;

    [[nodiscard]] std::size_t write_ring_(std::size_t n) noexcept;

    PcmFeedWires& wires_;
    const os::IClock& clock_;
    infra::OptRef<const svc::Vfs> vfs_{};
    PcmLatch::Worker park_;
    PcmFeedWires::Media::Worker media_;

    std::optional<hal::FpgaMemory> ring_{};

    xthread::ReleaseGen ring_stamp_{};
    std::unique_ptr<cores::IPcmSource> src_{};
    cores::PcmRing ring_geom_{};
    cores::PcmRingPoint wr_{};
    proto::FileSize position_{};
    cores::PcmExtent extent_{};
    bool playing_ = false;
    bool paused_ = false;
    bool draining_ = false;
    bool primed_ = false;
    bool drained_ = false;
    infra::Tally served_{};

    cores::PcmHandovers rings_ended_{};
    cores::PcmHandovers sources_ended_{};

    std::optional<PcmLatch::Taken> taken_{};

    infra::CellGen rp_seen_{};
    cores::PcmRingPoint read_val_{};
    os::RawMonotonicClock::time_point drain_until_{};
    cores::PcmFeedState published_{};

    std::byte staging_[kPcmChunkBytes]{};
};

static_assert(
    hal::seat_of(hal::kSeatPolicyTable, SeatTag::Pcm).spawn == hal::SpawnKind::Create,
    "T-PCM is spawned, not promoted in place: PcmMain::start is a "
    "thread body reached through ThreadAssembly::trampoline<PcmMain>, "
    "the same shape as RtMain::start behind trampoline<RtMain>."
);
static_assert(
    hal::seat_of(hal::kSeatPolicyTable, SeatTag::Pcm).policy == hal::SchedPolicy::Fifo
        && hal::seat_of(hal::kSeatPolicyTable, SeatTag::Pcm).prio
            < hal::seat_of(hal::kSeatPolicyTable, SeatTag::RT).prio,
    "This seat blocks on poll(2) and on file reads, "
    "and it must never be able to preempt the sole GPO owner."
);
static_assert(
    !hal::may_share_rt_cpu(SeatTag::Pcm),
    "thread_map.h's rt_cpu_reserved, restated where the worker is: up "
    "to 8 KiB of memcpy into uncached FPGA DDR per pass must not "
    "contend for the CPU the executive's 5 ms cadence is measured "
    "on."
);
static_assert(
    hal::seat_of(hal::kSeatPolicyTable, SeatTag::Pcm).stack_bytes == hal::kFifoStackBytes,
    "the staging buffer is a MEMBER, not a frame: the row's stack is "
    "the FIFO stack every created RT seat takes, unchanged."
);

}
