// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/cd/cd_dialect_facts.h"
#include "cores/cd/cd_dialect_ports.h"
#include "cores/cd/cd_engine.h"
#include "cores/cd/cd_io_indices.h"
#include "cores/cd/cd_engine_stats.h"
#include "cores/cd/cd_profile.h"
#include "cores/core_window.h"
#include "cores/cd/saturn_cdd_frame.h"
#include "cores/cd/saturn_stock_toc.h"
#include "cores/cd/saturn_mode.h"
#include "cores/types.h"
#include "cores/cd/saturn_pending.h"
#include "cores/cd/saturn_ring.h"
#include "cores/cd/saturn_seek.h"
#include "cores/cd/saturn_slot_ring.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "svc/disc/disc_read_service.h"
#include "svc/disc/sector_header.h"
#include "svc/disc/track.h"

namespace mister::cores::cd {

class SaturnCddEngine final : public CdEngine {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::size_t kBootHeaderBytes = 256;

    SaturnCddEngine(
        const CdDialectFacts& facts,
        const CdProfile::SaturnFacts& row,
        const os::IClock& c,
        infra::OptRef<ICoreWindow> window,
        DescriptorIo io
    )
        : CdEngine(facts.profile.ticks, c, 255),
          facts_(facts),
          row_(row),
          io_(io),
          window_(window) {
        reset_status_();
    }

    [[nodiscard]] bool toc_at_index1() const noexcept { return toc_at_index1_; }

    [[nodiscard]] bool read_skips_seek() const noexcept { return read_skips_seek_; }

    [[nodiscard]] infra::Tally declines() const noexcept { return declines_; }

    [[nodiscard]] bool header_owed() const noexcept { return header_owed_; }

    [[nodiscard]] std::span<const std::uint8_t, SaturnCddFrame::kBytes>
    status_frame() const noexcept {
        return stat_.bytes;
    }

private:
    enum class State : std::uint8_t {
        Idle = 0,
        Open = 1,
        ReadToc = 2,
        Read = 3,
        Stop = 5,
        Seek = 6,
        SeekRing = 8,
    };

    enum class Sent : std::uint8_t { Yes, Declined };
    using StatField = SaturnCddFrame::Field;
    using StatusCode = SaturnCddFrame::StatusCode;
    using RingPhase = SaturnCddFrame::RingPhase;
    using Opcode = SaturnCddFrame::Opcode;

    [[nodiscard]] Ex<void> do_accept(const CdCommandWords& cmd, CdDialectPorts& p) override;
    [[nodiscard]] Ex<void> do_tick(CdDialectPorts& p) override;

    [[nodiscard]] Ex<void> do_push_sector(CdDialectPorts&) override { return {}; }

    void do_notify_disc(bool loaded, const svc::disc::DiscGeometry& geom) noexcept override;
    void do_reset_machine() noexcept override;
    bool do_streaming(const svc::disc::DiscGeometry& geom) const noexcept override;
    DriveView do_drive_view(const svc::disc::DiscGeometry& geom) const noexcept override;

    [[nodiscard]] CdDriveState drive_state_(bool is_data) const noexcept;

    std::size_t do_command_word_count() const noexcept override { return 6; }

    std::optional<cdwire::Selector> do_command_selector() const noexcept override {
        return std::nullopt;
    }

    void do_after_command_round() noexcept override {}

    [[nodiscard]] CdEngineStats do_stats() const noexcept override { return stats_; }

    [[nodiscard]] CdSpeedIndex do_speed_index() const noexcept override {
        return CdSpeedIndex{static_cast<std::uint8_t>(speed_)};
    }

    [[nodiscard]] Ex<std::span<const std::byte>> do_disc_descriptor(
        std::span<std::byte, kMaxDescriptorBytes> out,
        const svc::disc::DiscGeometry& geom
    ) override;

    void reset_status_() noexcept;
    void command_exec_(const svc::disc::DiscGeometry& geom) noexcept;
    void process_(const svc::disc::DiscGeometry& geom) noexcept;
    void fill_position_(
        StatusCode code,
        std::uint8_t q,
        bool pause_msf,
        const svc::disc::DiscGeometry& geom
    ) noexcept;
    [[nodiscard]] Ex<void> update_(CdDialectPorts& p);
    [[nodiscard]] Ex<Sent> read_pass_(CdDialectPorts& p);
    [[nodiscard]] Ex<Sent> data_sector_send_(CdDialectPorts& p);
    [[nodiscard]] Ex<Sent> audio_sector_send_(CdDialectPorts& p);
    [[nodiscard]] Ex<void> ring_sector_send_(CdDialectPorts& p);
    [[nodiscard]] Ex<void> send_mode_(SaturnModeWord mode, ICdLink& link);
    [[nodiscard]] bool take_header_(const svc::disc::DiscGeometry& geom) noexcept;
    void prime_(const svc::disc::DiscGeometry& geom) noexcept;
    void retrack_(const svc::disc::DiscGeometry& geom) noexcept;

    [[nodiscard]] svc::TrackIndex track_by_lba_(
        HeadLba lba,
        const svc::disc::DiscGeometry& geom
    ) const noexcept;
    [[nodiscard]] std::uint32_t index_by_lba_(svc::TrackIndex track, HeadLba lba) const noexcept;
    [[nodiscard]] SectorCount offset_by_index_(
        svc::TrackNumber tno,
        std::uint32_t idx,
        const svc::disc::DiscGeometry& geom
    ) const noexcept;
    [[nodiscard]] HeadLba start_of_(svc::TrackIndex track) const noexcept;
    [[nodiscard]] bool is_data_(
        svc::TrackIndex track,
        const svc::disc::DiscGeometry& geom
    ) const noexcept;
    [[nodiscard]] std::uint32_t sector_size_(
        svc::TrackIndex track,
        const svc::disc::DiscGeometry& geom
    ) const noexcept;

    [[nodiscard]] std::optional<svc::disc::SectorHeader> data_header_(
        const svc::disc::DiscGeometry& geom
    ) const noexcept;

    CdDialectFacts facts_;
    const CdProfile::SaturnFacts& row_;

    DescriptorIo io_;

    infra::OptRef<ICoreWindow> window_;
    CdEngineStats stats_{};

    SaturnCddFrame comm_{};
    SaturnCddFrame stat_{};
    State state_ = State::Open;
    HeadLba lba_{};
    svc::TrackIndex track_{};
    std::uint32_t index_ = 0;
    HeadLba seek_lba_{};
    std::uint32_t toc_pos_ = 0;
    PollTicks seek_delay_{};
    std::int32_t speed_ = 0;
    bool lid_open_ = true;
    SaturnPending pend_{};
    bool audio_first_ = false;

    std::int32_t seek_ring_time_ = 1;

    SaturnSlotRing data_ring_{};
    SaturnSlotRing audio_ring_{};

    SaturnStockToc stock_toc_{};

    bool toc_at_index1_ = false;
    bool read_skips_seek_ = false;
    bool header_owed_ = false;
    infra::Tally declines_{};

    struct AudioSector {
        std::array<std::uint8_t, svc::disc::kRawFrameBytes> data{};
        std::optional<HeadLba> lba{};
    };

    std::uint8_t sec_[svc::disc::kRawFrameBytes] = {};
    std::array<AudioSector, 2> aud_{};
    std::uint8_t header_[kBootHeaderBytes] = {};
};

}
