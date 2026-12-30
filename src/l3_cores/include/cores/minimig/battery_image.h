// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "cores/drive_tally.h"
#include "cores/minimig/cd_bridge.h"
#include "cores/minimig/cd_bus.h"
#include "cores/minimig/cd_status.h"
#include "cores/minimig/guest_resets.h"
#include "cores/nvram_store.h"
#include "infra/byte_count.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/disk_act.h"
#include "proto/disk_address.h"
#include "proto/types.h"
#include "svc/card_writer.h"
#include "svc/vfs.h"

namespace mister::cores::minimig {

class BatteryImage {
    TASTY_SEAT_RESIDENT(Io);

public:
    using BulkBytes = cd_bus::BulkBytes;
    using Instant = proto::DiskAct::NotBefore;

    enum class NoFile : std::uint8_t { KeepChip, Blank };

    struct Row {
        proto::DiskAddress at{};
        infra::ByteCount bytes{};
        infra::ByteCount file_bytes{};
        proto::ReplyMask dirty{};
        NoFile no_file = NoFile::KeepChip;
    };

    static const Row kCdtvNvram;
    static const Row kCdtvCard;

    static constexpr std::chrono::milliseconds kVerifyAfter{100};

    static constexpr std::chrono::milliseconds kReadAgain{100};

    static constexpr infra::Tally kTries{3};

    static constexpr infra::ByteCount kFileMost{64 * 1024};

    BatteryImage(const svc::Vfs& vfs, const Row& row);

    void follow(const SavePath& path) noexcept;

    void reset() noexcept;

    void forget() noexcept;
    void on_status(CdStatus status) noexcept;

    void osd_opened() noexcept;

    void leaving() noexcept;

    [[nodiscard]] bool owes_leaving() const noexcept {
        return store_to_.has_value() || (load_state_ == Load::Proving && written_);
    }

    [[nodiscard]] proto::DiskAct next(Instant now, BulkBytes bulk) noexcept;

    void settled(std::span<const std::byte> bulk) noexcept;

    void lost() noexcept { out_ = Out::None; }

    [[nodiscard]] std::optional<Instant> deadline() const noexcept;

    [[nodiscard]] std::string_view path() const noexcept { return path_.view(); }

    void add_to(DriveTally& all) const noexcept;

private:
    enum class Load : std::uint8_t { Settled, Owed, Proving, Unproven };

    enum class Out : std::uint8_t { None, Load, Verify, Store };

    struct Home {
        Out why = Out::None;
        GuestResets resets{};
        bool written_before = false;
    };

    [[nodiscard]] proto::DiskAct load_(Instant now, BulkBytes bulk) noexcept;
    [[nodiscard]] proto::DiskAct dump_(Out why) noexcept;
    void judge_(const Home& home, Instant now) noexcept;
    void judge_load_(const Home& home) noexcept;
    void judge_store_(const Home& home, Instant now) noexcept;

    [[nodiscard]] bool dirty_() const noexcept {
        return !stale_dirt_ && status_.word.intersects(row_.dirty);
    }

    [[nodiscard]] std::optional<std::vector<std::byte>> read_file_(std::string_view path) const;
    [[nodiscard]] bool save_(std::string_view path, std::span<const std::byte> image) noexcept;

    const svc::Vfs& vfs_;
    svc::CardWriter writer_;
    const Row row_;

    SavePath path_{};
    CdStatus status_{};
    std::optional<GuestResets> resets_seen_{};
    bool counts_resets_ = false;

    Load load_state_ = Load::Settled;
    infra::Tally load_tries_{};
    GuestResets loaded_under_{};
    std::optional<Instant> verify_due_{};
    std::vector<std::byte> loaded_;

    bool written_ = false;
    bool unsaved_ = false;
    bool stale_dirt_ = false;
    bool leaving_ = false;
    std::optional<SavePath> store_to_{};
    infra::Tally store_tries_{};
    Instant read_again_at_{};
    std::vector<std::byte> read_;
    std::vector<std::byte> whole_;
    bool has_whole_ = false;

    Out out_ = Out::None;
    GuestResets out_resets_{};
    bool out_written_ = false;
    std::optional<Home> home_{};

    struct Counts {
        infra::Tally written{};
        infra::Tally load_failures{};
        infra::Tally blocked{};
        infra::Tally erases_refused{};
        infra::Tally failures{};
    };

    Counts counts_{};
};

inline constexpr BatteryImage::Row BatteryImage::kCdtvNvram{
    .at = cd_bridge::kCdtvNvram,
    .bytes = infra::ByteCount{16 * 1024},
    .file_bytes = infra::ByteCount{32 * 1024},
    .dirty = CdStatus::kCdtvNvramDirty,
    .no_file = BatteryImage::NoFile::KeepChip
};
inline constexpr BatteryImage::Row BatteryImage::kCdtvCard{
    .at = cd_bridge::kCdtvCard,
    .bytes = infra::ByteCount{8 * 1024},
    .file_bytes = infra::ByteCount{8 * 1024},
    .dirty = CdStatus::kCdtvCardDirty,
    .no_file = BatteryImage::NoFile::Blank
};
static_assert(
    BatteryImage::kCdtvNvram.bytes <= infra::ByteCount{proto::kDiskSlotBytes}
        && BatteryImage::kCdtvCard.bytes <= infra::ByteCount{proto::kDiskSlotBytes},
    "one held act moves a whole image"
);

}
