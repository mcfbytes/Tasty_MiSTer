// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "cores/cd/cd_dialect_ports.h"
#include "cores/cd/cd_engine.h"
#include "cores/cd/cd_io_indices.h"
#include "cores/cd/cd_engine_stats.h"
#include "cores/cd/cd_profile.h"
#include "cores/cd/lent_disc.h"
#include "cores/cd/cdwire.h"
#include "cores/cd/poll_ticks.h"
#include "cores/cd/sega_cdd_stat.h"
#include "cores/cd/sega_frame_word.h"
#include "cores/types.h"
#include "infra/listed_enum.h"
#include "infra/prelude.h"
#include "svc/types.h"

namespace mister::cores::cd {

enum class SegaCddCommand : std::uint8_t {
    Idle = 0x0,
    Stop = 0x1,
    Toc = 0x2,
    Play = 0x3,
    Seek = 0x4,
    Pause = 0x6,
    Resume = 0x7,
    FwScan = 0x8,
    RwScan = 0x9,
    TrackMove = 0xA,
    TrackPlay = 0xB,
    TrayClose = 0xC,
    TrayOpen = 0xD,
};

inline constexpr std::array<SegaCddCommand, 13> kSegaCddCommands{
    SegaCddCommand::Idle,
    SegaCddCommand::Stop,
    SegaCddCommand::Toc,
    SegaCddCommand::Play,
    SegaCddCommand::Seek,
    SegaCddCommand::Pause,
    SegaCddCommand::Resume,
    SegaCddCommand::FwScan,
    SegaCddCommand::RwScan,
    SegaCddCommand::TrackMove,
    SegaCddCommand::TrackPlay,
    SegaCddCommand::TrayClose,
    SegaCddCommand::TrayOpen,
};

enum class TocSubmode : std::uint8_t {
    Position = 0,
    TrackRelative = 1,
    TrackNumber = 2,
    LeadOut = 3,
    FirstLast = 4,
    TrackInfo = 5,
    SubQ = 6,
};

namespace detail {

[[nodiscard]] constexpr std::optional<SegaCddCommand> sega_command_of(std::uint8_t raw) noexcept {
    for (const SegaCddCommand c : kSegaCddCommands)
        if (static_cast<std::uint8_t>(c) == raw)
            return c;
    return std::nullopt;
}

[[nodiscard]] constexpr std::optional<TocSubmode> toc_submode_of(std::uint8_t raw) noexcept {
    constexpr std::array kAll{
        TocSubmode::Position,
        TocSubmode::TrackRelative,
        TocSubmode::TrackNumber,
        TocSubmode::LeadOut,
        TocSubmode::FirstLast,
        TocSubmode::TrackInfo,
        TocSubmode::SubQ
    };
    return infra::listed_enum_of(kAll, raw);
}

}

class SegaCddEngine final : public CdEngine {
    TASTY_SEAT_RESIDENT(RT);

public:
    SegaCddEngine(
        const CdProfile& profile,
        const CdProfile::SegaCddFacts& row,
        const os::IClock& c,
        SectorIo io
    )
        : CdEngine(profile.ticks, c, 255),
          row_(row),
          io_(io) {}

private:
    class CddaRead {
        TASTY_SEAT_RESIDENT(RT);

    public:
        [[nodiscard]] HeadLba at(HeadLba head) const noexcept { return head + lead_; }

        void locate() noexcept { lead_ = SectorCount{}; }

        void reprime() noexcept { primed_ = false; }

        [[nodiscard]] SectorCount frame_sectors() noexcept {
            const SectorCount n = primed_ ? SectorCount{1} : SectorCount{2};
            primed_ = true;
            return n;
        }

        void read(SectorCount n) noexcept { lead_ += n - SectorCount{1}; }

    private:
        SectorCount lead_{};
        bool primed_ = false;
    };

    class Comm {
    public:
        enum : unsigned { kOpcodeNibble = 0, kBcd0TensNibble = 2, kTocSubmodeNibble = 3 };

        [[nodiscard]] static Comm of(SegaFrameWord frame) noexcept;

        [[nodiscard]] std::optional<SegaCddCommand> opcode() const noexcept { return opcode_; }

        [[nodiscard]] std::optional<TocSubmode> toc_submode() const noexcept {
            return toc_submode_;
        }

        [[nodiscard]] std::uint8_t digits(SegaCddStat::BcdSlot slot) const noexcept {
            return digits_[SegaCddStat::bcd_slot_index(slot)];
        }

        [[nodiscard]] cdwire::Msf msf() const noexcept {
            return cdwire::Msf{
                digits(SegaCddStat::BcdSlot::Bcd0),
                digits(SegaCddStat::BcdSlot::Bcd1),
                digits(SegaCddStat::BcdSlot::Bcd2)
            };
        }

    private:
        std::optional<SegaCddCommand> opcode_{};
        std::optional<TocSubmode> toc_submode_ = TocSubmode::Position;
        std::array<std::uint8_t, 3> digits_{};
    };

    static constexpr PollTicks kLoadSettleTicks{10};

    struct Cdd {
        Cdd() noexcept { stat.set_status(SegaCddStatus::NoDisc); }

        SegaCddStatus status = SegaCddStatus::NoDisc;
        SegaCddStat stat{};
        bool is_data = true;
        bool loaded = false;
        bool has_command = false;
        PollTicks latency = kLoadSettleTicks;
        HeadLba lba{};
        CddaRead cdda{};
        svc::TrackIndex track{};
        SectorCount scan_offset{};
    };

    [[nodiscard]] Ex<void> do_accept(const CdCommandWords& cmd, CdDialectPorts& p) override;
    [[nodiscard]] Ex<void> do_tick(CdDialectPorts& p) override;
    void do_notify_disc(bool loaded, LentDisc& disc) noexcept override;
    void do_reset_machine() noexcept override;
    bool do_streaming(const svc::disc::DiscGeometry& geom) const noexcept override;

    DriveView do_drive_view(const svc::disc::DiscGeometry&) const noexcept override {
        return DriveView{
            .state = drive_state_of(st_.status, st_.is_data),
            .track = st_.track,
            .lba = st_.lba,
            .audio_lba = st_.cdda.at(st_.lba),
            .is_data = st_.is_data
        };
    }

    std::size_t do_command_word_count() const noexcept override { return 3; }

    std::optional<cdwire::Selector> do_command_selector() const noexcept override {
        return cdwire::kCddGetCmd;
    }

    void do_after_command_round() noexcept override {}

    [[nodiscard]] CdEngineStats do_stats() const noexcept override { return stats_; }

    [[nodiscard]] CdSpeedIndex do_speed_index() const noexcept override { return speed_index_; }

    [[nodiscard]] Ex<void> update_(CdDialectPorts& p);
    [[nodiscard]] Ex<void> send_sector_(CdDialectPorts& p);

    std::span<const std::uint8_t> subcode_stage_(LentDisc& disc);
    void command_exec_(const Comm& command, LentDisc& disc);
    void seek_(HeadLba lba, bool play, LentDisc& disc);

    bool can_send_ready_(svc::disc::TrackType type, bool skip_mode1, ICdLink& link);

    void hint_at_(HeadLba lba, LentDisc& disc) noexcept;
    void pump_pipeline_(LentDisc& disc) noexcept;

    static constexpr std::size_t kFramePairBytes = 2 * svc::disc::kRawFrameBytes;
    static constexpr std::size_t kSubcodeStageBytes = 100;

    const CdProfile::SegaCddFacts& row_;

    SectorIo io_;
    CdEngineStats stats_{};

    std::array<std::uint8_t, kFramePairBytes> sec_buf_{};
    std::array<std::uint8_t, kSubcodeStageBytes> sub_buf_{};
    Cdd st_{};

    CdSpeedIndex speed_index_{};
};

}
