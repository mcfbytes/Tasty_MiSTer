// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "cores/minimig/cd_bus.h"
#include "cores/minimig/akiko_drive_status.h"
#include "cores/minimig/akiko_opcode.h"
#include "cores/minimig/akiko_pickup.h"
#include "cores/minimig/akiko_prefetch.h"
#include "cores/minimig/akiko_subcode.h"
#include "cores/minimig/akiko_toc.h"
#include "cores/minimig/akiko_wire.h"
#include "cores/minimig/cd_disc.h"
#include "cores/minimig/cd_pace.h"
#include "cores/minimig/cd_status.h"
#include "cores/minimig/guest_resets.h"
#include "cores/drive_tally.h"
#include "cores/nvram_store.h"
#include "hal/types.h"
#include "infra/byte_count.h"
#include "infra/fixed_ring.h"
#include "infra/seat.h"
#include "proto/disk_act.h"
#include "proto/drive_speed.h"
#include "proto/types.h"
#include "svc/card_writer.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::cores::minimig::akiko {

enum class Handshake : std::uint8_t { Fresh, Greeted, Identified };

enum class PlayEnd : std::uint8_t { Error, Playing, Ended };

enum class PlayNotice : std::uint8_t { None, Starting, Settling, Ended, Failed };

struct SectorCounter {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr SectorCounter of(hal::LinkWord word) noexcept {
        return SectorCounter{word.bits()};
    }

    [[nodiscard]] constexpr proto::BlockCount offset() const noexcept {
        return proto::BlockCount{v};
    }

    friend constexpr bool operator==(SectorCounter, SectorCounter) = default;
};

struct SectorRun {
    TASTY_SEAT_EXEMPT(component);
    SectorCounter last{};
    proto::BlockCount turned{};

    [[nodiscard]] constexpr proto::BlockCount total(SectorCounter now) noexcept {
        constexpr SectorCounter kTop{std::numeric_limits<std::uint16_t>::max()};
        constexpr proto::BlockCount kTurn{kTop.offset() + proto::BlockCount{1}};
        if (now.offset() < last.offset())
            turned = last == kTop && now == SectorCounter{} ? turned + kTurn : proto::BlockCount{};
        last = now;
        return turned + now.offset();
    }
};

}

namespace mister::cores::minimig {

class AkikoDrive {
    TASTY_SEAT_RESIDENT(Io);

public:
    using BulkBytes = cd_bus::BulkBytes;
    using Instant = proto::DiskAct::NotBefore;

    static constexpr std::size_t kNvramBytes = 1024;

    static constexpr std::chrono::milliseconds kSwapSettle{700};

    static constexpr std::chrono::milliseconds kSpinUpCold{8800};
    static constexpr std::chrono::milliseconds kSpinUpWarm{3500};

    static constexpr std::chrono::microseconds kTocPeriod{1667};

    static constexpr std::chrono::microseconds kTurnAround{1000};

    static constexpr std::chrono::microseconds kPlayNotify{640};

    static constexpr std::chrono::milliseconds kVerifyAfter{100};

    static constexpr std::chrono::milliseconds kReadAgain{100};

    static constexpr std::chrono::milliseconds kPass{1};

    enum class Pending : std::uint8_t { None, Write, LastSector, Audio, Flush, Reply, NvramDump };

    explicit AkikoDrive(const svc::Vfs& vfs) : vfs_(vfs), writer_(vfs) {}

    void init() noexcept;

    void forget() noexcept;

    void set_active(bool on) noexcept { active_ = on; }

    void set_speed(proto::DriveSpeed speed) noexcept { speed_ = speed; }

    void bind(std::optional<CdDisc> disc, std::string_view path) noexcept;

    void on_status(CdStatus status) noexcept;

    void on_command(std::span<const std::byte> bytes) noexcept;
    void on_sector_counter(akiko::SectorCounter counter) noexcept;

    void on_osd(bool shown) noexcept;

    void leaving() noexcept;

    [[nodiscard]] bool owes_leaving() const noexcept {
        return leaving_ && store_to_ && !store_to_->empty();
    }

    void settled(std::span<const std::byte> bulk) noexcept;

    [[nodiscard]] proto::DiskAct next(Instant now, BulkBytes bulk) noexcept;

    [[nodiscard]] proto::DiskAct owed(BulkBytes bulk) noexcept;

    [[nodiscard]] std::optional<Instant> deadline(Instant now) const noexcept;

    void lost() noexcept;

    [[nodiscard]] Pending pending() const noexcept { return pending_; }

    [[nodiscard]] akiko::Handshake initialized() const noexcept { return initialized_; }

    [[nodiscard]] bool playing() const noexcept { return playing_; }

    [[nodiscard]] std::string_view save_path() const noexcept { return save_path_.view(); }

    [[nodiscard]] bool save_load_failed() const noexcept {
        return save_load_ == SaveLoad::Unproven && !verify_due_;
    }

    [[nodiscard]] const akiko::AkikoToc& toc() const noexcept { return toc_; }

    [[nodiscard]] const DriveTally& tally() const noexcept { return tally_; }

private:
    enum class Media : std::uint8_t { Unknown, Absent, Present };

    enum class Swap : std::uint8_t { None, Removal, Settling };

    enum class Dump : std::uint8_t { Verify, Store };

    enum class SaveLoad : std::uint8_t { Settled, Owed, Unproven };

    struct NvramRead {
        GuestResets resets{};
        bool dirty = false;
        bool guest_ran = false;
        bool seen_down = false;
        std::array<std::byte, kNvramBytes> image{};
    };

    enum class Answer : std::uint8_t { Cut, Doubted, Whole };

    struct Command {
        akiko::Frame bytes{};
        infra::ByteCount len{};
    };

    struct DataRead {
        Instant from{};
        proto::Lba base{};
        std::optional<proto::Lba> end{};
        akiko::SectorRun run{};
    };

    struct CddaPlay {
        proto::Lba next{};
        proto::Lba end{};
    };

    static constexpr std::size_t kQueued = 512;

    void media_edge_(Instant now) noexcept;
    [[nodiscard]] proto::DiskAct saves_(Instant now, BulkBytes bulk) noexcept;
    [[nodiscard]] proto::DiskAct pushes_(Instant now, BulkBytes bulk) noexcept;
    [[nodiscard]] proto::DiskAct notices_(Instant now, BulkBytes bulk) noexcept;
    [[nodiscard]] proto::DiskAct cdda_(BulkBytes bulk) noexcept;
    [[nodiscard]] proto::DiskAct sector_(Instant now, BulkBytes bulk) noexcept;
    [[nodiscard]] proto::DiskAct command_(Instant now, BulkBytes bulk) noexcept;

    void dispatch_(const Command& c, Instant now) noexcept;
    void cmd_stop_(const Command& c) noexcept;
    void cmd_pause_(const Command& c, bool pause) noexcept;
    void cmd_multi_(const Command& c, Instant now) noexcept;
    void play_(proto::Lba start, std::optional<proto::Lba> end, Instant now) noexcept;
    void cmd_led_(const Command& c) noexcept;
    void cmd_subq_(const Command& c) noexcept;
    void cmd_info_(const Command& c) noexcept;
    void cmd_bad_(const Command& c, akiko::DriveStatus err) noexcept;
    void playend_(akiko::PlayEnd state) noexcept;

    void announce_(bool present) noexcept;

    void reply_(std::span<const std::byte> payload) noexcept;

    [[nodiscard]] bool mounted_() const noexcept { return active_ && disc_.has_value(); }

    [[nodiscard]] bool present_() const noexcept { return media_ == Media::Present; }

    [[nodiscard]] std::span<const Track> tracks_() const noexcept;

    [[nodiscard]] bool audio_at_(proto::Lba lba) const noexcept;

    void guest_reset_() noexcept;

    void halt_() noexcept;

    void spin_up_(Instant now) noexcept;

    [[nodiscard]] bool spinning_up_(Instant now) const noexcept {
        return speed_ == proto::DriveSpeed::Original && now < spun_up_at_;
    }

    void end_scan_() noexcept;

    [[nodiscard]] proto::DiskAct load_nvram_(
        std::string_view path,
        Instant now,
        BulkBytes bulk
    ) noexcept;

    void load_lost_() noexcept;
    [[nodiscard]] proto::DiskAct dump_(Dump why) noexcept;
    void dumped_(std::span<const std::byte> image) noexcept;

    void owe_store_() noexcept;

    [[nodiscard]] proto::DiskAct store_(Instant now) noexcept;

    [[nodiscard]] Answer judged_() const noexcept;

    [[nodiscard]] SavePath save_file_() const noexcept;
    [[nodiscard]] bool save_(std::string_view path, std::span<const std::byte> image) noexcept;

    void reload_after_a_reset_() noexcept;

    [[nodiscard]] proto::DiskAct written_(proto::DiskAct act) noexcept;

    const svc::Vfs& vfs_;
    svc::CardWriter writer_;
    std::optional<CdDisc> disc_;
    akiko::AkikoPrefetch prefetch_;
    akiko::AkikoToc toc_;
    CdStatus status_{};
    bool active_ = false;
    proto::DriveSpeed speed_ = proto::DriveSpeed::Original;

    akiko::AkikoPickup pickup_{};
    std::string disc_path_{};
    std::optional<std::chrono::milliseconds> spin_owed_{};
    Instant spun_up_at_{};

    akiko::Handshake initialized_ = akiko::Handshake::Fresh;
    bool paused_ = false;
    bool playing_ = false;
    bool led_on_ = false;
    std::optional<DataRead> read_{};
    std::optional<CddaPlay> cdda_play_{};
    akiko::PlayNotice notice_ = akiko::PlayNotice::None;
    Instant notify_at_{};
    proto::Lba cdda_pos_{};
    Media media_ = Media::Unknown;
    bool media_push_pending_ = false;
    bool media_event_ = false;
    Swap swap_ = Swap::None;
    Instant arrival_at_{};
    std::optional<Instant> toc_last_{};
    bool scan_tail_ = false;
    Instant commands_held_to_{};
    std::optional<GuestResets> resets_seen_{};
    bool counts_resets_ = false;
    bool reloading_ = false;

    infra::FixedRing<Command, kQueued> commands_{};
    std::optional<akiko::SectorCounter> counter_{};
    bool front_deferred_ = false;
    std::optional<Command> reply_owed_{};
    bool flush_owed_ = false;
    std::optional<akiko::Subcode> subcode_owed_{};
    Pending pending_ = Pending::None;
    bool music_turn_ = false;

    SavePath save_path_{};
    SaveLoad save_load_ = SaveLoad::Settled;
    bool unsaved_ = false;
    bool osd_was_shown_ = false;
    bool leaving_ = false;
    std::optional<Instant> verify_due_{};
    SavePath verify_path_{};

    std::optional<SavePath> store_to_{};
    std::optional<NvramRead> read_out_{};
    Instant read_again_at_{};
    Dump dump_for_ = Dump::Verify;

    DriveTally tally_{};
};

}
