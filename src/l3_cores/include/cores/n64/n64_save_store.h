// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <string_view>

#include "cores/n64/n64_save_order.h"
#include "cores/n64/n64_save_plan.h"
#include "cores/n64/n64_memory_type.h"
#include "cores/n64/n64_rom.h"
#include "cores/save_row_count.h"
#include "cores/n64/save_word_reverse.h"
#include "cores/n64/n64_save_layout.h"
#include "cores/types.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/block_geometry.h"
#include "proto/types.h"
#include "svc/card_writer.h"
#include "svc/file.h"
#include "svc/mount_refusal.h"
#include "svc/move_names.h"
#include "svc/slot_path.h"
#include "svc/storage_backend.h"
#include "svc/vfs.h"

namespace mister::svc {
class SaveStageKeeper;
}

namespace mister::cores::n64 {

class SaveChannelStore final : public svc::IStorageBackend {
    TASTY_SEAT_RESIDENT(Io);

public:
    static constexpr std::size_t kMaxSliceBytes = proto::kBlockStagingBytes;

    static constexpr std::size_t kMaxPartitionBytes = 0x20000;

    explicit SaveChannelStore(
        const svc::Vfs& vfs,
        infra::OptRef<xthread::WakeFlag> activity = {},
        infra::OptRef<svc::MountRefusalCell> refusals = {},
        infra::OptRef<svc::SaveStageKeeper> keeper = {}
    ) noexcept;
    SaveChannelStore(const SaveChannelStore&) = delete;
    SaveChannelStore& operator=(const SaveChannelStore&) = delete;

    [[nodiscard]] Ex<proto::FileSize> open_extent(
        proto::SlotIndex slot,
        const svc::BlockCtl::StorageOrder& order
    ) override;

    void release(proto::SlotIndex slot) noexcept override;

    void note_tag(proto::ImageTag tag) noexcept override;

    [[nodiscard]] Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) override;
    [[nodiscard]] Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) override;

    [[nodiscard]] infra::Tally unchanged_writes() const noexcept { return unchanged_; }

    [[nodiscard]] infra::Tally stray_requests() const noexcept { return stray_; }

    [[nodiscard]] infra::Tally clamped_writes() const noexcept { return clamped_; }

    [[nodiscard]] infra::Tally lent_paks() const noexcept { return lent_paks_; }

    [[nodiscard]] infra::Tally layout_errors() const noexcept { return layout_errors_; }

    [[nodiscard]] infra::Tally creates() const noexcept { return creates_; }

    [[nodiscard]] infra::Tally migrated() const noexcept { return migrated_; }

    [[nodiscard]] bool holds(SaveRow row) const noexcept {
        const auto part = parts_.find(row);
        return part && part->is_open();
    }

private:
    class OpenPartition {
        TASTY_SEAT_RESIDENT(Io);

    public:
        void claim(proto::SlotIndex slot) noexcept { slot_ = slot; }

        [[nodiscard]] bool claimed_by(proto::SlotIndex slot) const noexcept {
            return slot_ == slot;
        }

        void release() noexcept {
            slot_.reset();
            close();
        }

        [[nodiscard]] Ex<proto::FileSize> open(svc::CardWriter& card, std::string_view path);

        void close() noexcept {
            file_.reset();
            on_disk_ = proto::FileSize{};
        }

        [[nodiscard]] bool is_open() const noexcept { return file_ != nullptr; }

        [[nodiscard]] infra::OptRef<svc::IFile> file() noexcept {
            return infra::opt_ref_of(file_.get());
        }

        [[nodiscard]] proto::FileSize on_disk() const noexcept { return on_disk_; }

    private:
        std::unique_ptr<svc::IFile> file_{};
        std::optional<proto::SlotIndex> slot_{};
        proto::FileSize on_disk_{};
    };

    [[nodiscard]] Ex<infra::ByteCount> write_rows_(
        proto::FileOffset at,
        std::span<const std::byte> src
    );

    [[nodiscard]] Ex<proto::FileSize> open_row_(
        proto::SlotIndex slot,
        const svc::BlockCtl::StorageOrder& order
    );

    void note_refusal_(proto::SlotIndex slot, svc::MountRefusal why) noexcept;

    void adopt_(const SavePlan& plan) noexcept;

    void close_lent_pak_() noexcept;

    [[nodiscard]] Ex<std::size_t> render_(const SaveOrder& o);

    [[nodiscard]] Ex<bool> migrate_(const SaveOrder& o);

    [[nodiscard]] Ex<bool> take_former_(const SaveOrder& o);
    [[nodiscard]] Ex<void> create_(const SaveOrder& o, std::size_t bytes);

    [[nodiscard]] Ex<SavePath> seat_pak_(const SaveOrder& o);

    [[nodiscard]] Ex<bool> keep_backup_(std::string_view save);

    [[nodiscard]] Ex<void> copy_pak_(const svc::MoveNames& names, proto::FileSize bytes);

    [[nodiscard]] bool all_blank_(std::span<const std::uint8_t> image) const noexcept;

    const svc::Vfs& vfs_;
    svc::CardWriter card_;
    infra::OptRef<xthread::WakeFlag> activity_{};
    infra::OptRef<svc::MountRefusalCell> refusals_{};
    infra::OptRef<svc::SaveStageKeeper> keeper_{};

    SavePlan plan_{};
    SaveLayout layout_{};
    proto::ImageTag key_{};
    infra::IndexedArray<OpenPartition, kMaxSaveRows, SaveRow> parts_{};
    svc::SlotPathText tmp_{};
    infra::Tally unchanged_{};
    infra::Tally stray_{};
    infra::Tally clamped_{};
    infra::Tally lent_paks_{};
    infra::Tally layout_errors_{};
    infra::Tally creates_{};
    infra::Tally migrated_{};
    std::uint8_t blank_[kMaxPartitionBytes]{};
    std::uint8_t scratch_[kMaxSliceBytes]{};
    std::uint8_t compare_[kMaxSliceBytes]{};

    SaveWordReverse word_reverse_{};
};

}
