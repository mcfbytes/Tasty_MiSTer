// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "app/pcm/pcm_command.h"
#include "app/pcm/pcm_feed_wires.h"
#include "app/pcm/pcm_media.h"
#include "cores/pcm_feed.h"
#include "cores/pcm_feed_state.h"
#include "cores/pcm_ring.h"
#include "cores/pcm_source_row.h"
#include "hal/fpga_memory.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::app::pcm {

class PcmRingFeeder final : public cores::IPcmFeed {
    TASTY_SEAT_RESIDENT(RT);

public:
    PcmRingFeeder(PcmFeedWires& wires, PcmCommands& commands) noexcept
        : wires_(wires),
          commands_(commands),
          park_(wires.latch.asker()),
          media_(wires.media.owner()) {}

    ~PcmRingFeeder() override = default;

    PcmRingFeeder(const PcmRingFeeder&) = delete;
    PcmRingFeeder& operator=(const PcmRingFeeder&) = delete;
    PcmRingFeeder(PcmRingFeeder&&) = delete;
    PcmRingFeeder& operator=(PcmRingFeeder&&) = delete;

    void request_park() noexcept;

    [[nodiscard]] bool park_acked() const noexcept { return park_.released(); }

    [[nodiscard]] Ex<void> adopt_ring(hal::FpgaMemory&& ring) noexcept;

    void adopt_source_row(cores::PcmSourceRow source) noexcept;

    void detach() noexcept;

    [[nodiscard]] bool attached() noexcept { return rings_handed_ != sample_ended_().rings; }

    [[nodiscard]] Ex<void> play(svc::TrackNumber track, bool loop) override;
    [[nodiscard]] Ex<void> stop() override;
    [[nodiscard]] Ex<void> resume() override;
    void observe_read_point(cores::PcmRingPoint at) noexcept override;
    [[nodiscard]] cores::PcmFeedState state() const noexcept override;
    [[nodiscard]] bool can_serve() noexcept override;

    [[nodiscard]] bool ready_for_source() noexcept override;

    [[nodiscard]] Ex<void> set_sheet(std::string_view sheet) override;

    [[nodiscard]] std::uint32_t wakes() const noexcept { return wires_.wakes.get(); }

    [[nodiscard]] std::uint32_t command_drops() const noexcept { return wires_.drops.get(); }

    [[nodiscard]] std::uint32_t command_discards() const noexcept { return wires_.discards.get(); }

    [[nodiscard]] PcmFeedWires::Media::Census media_census_for_test() const noexcept {
        return media_.census();
    }

private:
    friend struct PcmRingFeederTestAccess;

    void wake_main_() noexcept;
    [[nodiscard]] Ex<void> submit_(const PcmCommand& c) noexcept;
    void request_swap_() noexcept;

    [[nodiscard]] bool reap_media_() noexcept;

    template <class Alt>
    [[nodiscard]] Ex<void> hand_over_(PcmMedia& media) noexcept;

    struct Ended {
        cores::PcmHandovers rings{};
        cores::PcmHandovers sources{};
    };

    [[nodiscard]] Ended sample_ended_() noexcept;
    [[nodiscard]] bool source_live_() noexcept;

    PcmFeedWires& wires_;
    PcmCommands& commands_;
    PcmLatch::Asker park_;
    PcmFeedWires::Media::Owner media_;

    cores::PcmHandovers rings_handed_{};
    cores::PcmHandovers sources_handed_{};

    cores::PcmSourceRow source_row_{};
    Ended ended_{};

    cores::PcmRingPoint last_observed_{};
    bool ever_observed_ = false;
};

}
