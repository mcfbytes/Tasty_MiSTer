// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/cd/cd_dialect_facts.h"
#include "cores/cd/cd_dialect_ports.h"
#include "cores/cd/cd_engine.h"
#include "cores/cd/cd_engine_stats.h"
#include "cores/cd/cd_profile.h"
#include "cores/types.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "svc/disc/disc_read_service.h"

namespace mister::cores::cd {

class ThreeDoCddEngine final : public CdEngine {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::size_t kDiscInfoBytes = 2048;

    ThreeDoCddEngine(
        const CdDialectFacts& facts,
        const CdProfile::ThreeDoFacts&,
        const os::IClock& c
    )
        : CdEngine(facts.profile.ticks, c, 255),
          facts_(facts) {}

    [[nodiscard]] Ex<void> build_disc_info(
        std::span<std::byte, kDiscInfoBytes> out,
        const svc::disc::DiscGeometry& geom
    );

    [[nodiscard]] bool disc_loaded() const noexcept { return loaded_; }

private:
    enum class Op : std::uint8_t { Nop = 0x00, Read = 0x10, Next = 0x20, Refused = 0xFF };

    struct CddCommand {
        static constexpr std::size_t kWords = 4;
        Op op = Op::Refused;
        HeadLba target{};
        SectorCount blocks{};
        static constexpr std::size_t kBytes = kWords * sizeof(hal::LinkWord);
        [[nodiscard]] static CddCommand of(std::span<const std::uint8_t, kBytes> bytes) noexcept;
    };

    enum class State : std::uint8_t { Idle, Open, Read, Pause, Stop };

    [[nodiscard]] Ex<void> do_accept(const CdCommandWords& cmd, CdDialectPorts& p) override;
    [[nodiscard]] Ex<void> do_tick(CdDialectPorts& p) override;
    void do_notify_disc(bool loaded, const svc::disc::DiscGeometry& geom) noexcept override;
    void do_reset_machine() noexcept override;
    bool do_streaming(const svc::disc::DiscGeometry& geom) const noexcept override;
    DriveView do_drive_view(const svc::disc::DiscGeometry& geom) const noexcept override;

    [[nodiscard]] CdDriveState drive_state_() const noexcept;

    std::size_t do_command_word_count() const noexcept override { return CddCommand::kWords; }

    std::optional<cdwire::Selector> do_command_selector() const noexcept override {
        return std::nullopt;
    }

    void do_after_command_round() noexcept override {}

    [[nodiscard]] CdEngineStats do_stats() const noexcept override { return stats_; }

    [[nodiscard]] Ex<std::span<const std::byte>> do_disc_descriptor(
        std::span<std::byte, kMaxDescriptorBytes> out,
        const svc::disc::DiscGeometry& geom
    ) override;

    [[nodiscard]] bool do_descriptor_ready(const svc::disc::DiscGeometry& geom) override;

    void command_exec_(const CddCommand& command, const svc::disc::DiscGeometry& geom);
    [[nodiscard]] Ex<void> update_(CdDialectPorts& p);
    void hint_at_(HeadLba lba, const svc::disc::DiscGeometry& geom) noexcept;

    [[nodiscard]] bool stage_sector_(HeadLba head, const svc::disc::DiscGeometry& geom);

    enum class Sent : std::uint8_t { Yes, Declined };

    [[nodiscard]] Ex<Sent> data_sector_send_(
        std::span<const std::uint8_t> header,
        CdDialectPorts& p
    );

    CdDialectFacts facts_;
    CdEngineStats stats_{};

    std::uint8_t sec_buf_[svc::disc::kRawFrameBytes] = {};
    State state_ = State::Open;

    HeadLba lba_{};
    SectorCount block_reads_{};
    svc::TrackIndex track_{};
    bool read_pend_ = false;
    bool loaded_ = false;
    bool info_staged_ = false;
};

}
