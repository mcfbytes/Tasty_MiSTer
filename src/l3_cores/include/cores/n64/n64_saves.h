// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "cores/n64/n64_save_attach.h"
#include "cores/n64/n64_save_layout.h"
#include "cores/n64/n64_save_layout_key.h"
#include "cores/n64/n64_save_layout_bits.h"
#include "cores/n64/n64_save_order.h"
#include "cores/n64/n64_save_plan.h"
#include "cores/n64/save_rows.h"
#include "cores/n64/n64_save_store.h"
#include "cores/n64/n64_memory_type.h"
#include "cores/nvram_store.h"
#include "cores/save_channel.h"
#include "cores/save_row_count.h"
#include "cores/types.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/image_source.h"
#include "svc/storage_backend.h"
#include "svc/vfs.h"

namespace mister::cores::n64 {

class SaveChannel final : public ISaveChannel, public proto::IImageSource {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::size_t kMaxPartitionBytes = SaveChannelStore::kMaxPartitionBytes;
    static constexpr std::size_t kPakBytes = save_size(MemoryType::Cpak);

    static constexpr SaveRow kCartRow{0};
    static constexpr std::size_t kPathChars = SavePath::kCapacity;

    explicit SaveChannel(infra::OptRef<svc::IStorageBackend> store) noexcept;
    SaveChannel(const SaveChannel&) = delete;
    SaveChannel& operator=(const SaveChannel&) = delete;

    [[nodiscard]] Ex<void> plan(
        SaveLayoutBits live,
        std::string_view image_path,
        std::string_view core_dir,
        const SaveRows& rows,
        const FolderName& former = {},
        std::string_view pak_save = {}
    );

    void forget_plan() noexcept;

    void note_layout(SaveLayoutBits live) noexcept;
    void clear() noexcept;

    [[nodiscard]] std::uint64_t channel_bytes() const noexcept;

    [[nodiscard]] infra::Tally name_refusals() const noexcept { return name_refusals_; }

    [[nodiscard]] infra::Tally opens() const noexcept { return opens_; }

    [[nodiscard]] Ex<Mount> mount_at(SaveRow row);

    [[nodiscard]] infra::OptRef<const MountPlan> mount_plan() const noexcept override;
    [[nodiscard]] infra::OptRef<svc::IStorageBackend> backend() noexcept override;

    [[nodiscard]] std::span<const std::byte> compose_order(
        SaveRow row,
        OrderPart part
    ) noexcept override;

    [[nodiscard]] proto::IImageSource& descriptor() noexcept override {
        TASTY_SEAT_BODY(SaveChannel);
        return *this;
    }

    [[nodiscard]] infra::Tally open_failures() const noexcept override {
        TASTY_SEAT_BODY(SaveChannel);
        return open_failures_;
    }

    [[nodiscard]] proto::SlotAttributes attributes(proto::SlotIndex) const override;

    [[nodiscard]] proto::ImageTag request_tag(proto::SlotIndex) const noexcept override;
    void note_attached(proto::SlotIndex, bool exists, proto::FileSize) noexcept override;

private:
    [[nodiscard]] static constexpr std::size_t create_cap(SaveRow row) noexcept {
        return row == kCartRow ? kMaxPartitionBytes : kPakBytes;
    }

    SaveLayoutKey layout_key_{};
    bool layout_set_ = false;
    std::optional<NvramStore> store_{};
    std::uint64_t total_ = 0;

    std::optional<MountPlan> mount_plan_{};
    infra::Tally name_refusals_{};
    infra::Tally opens_{};
    infra::Tally open_failures_{};

    infra::IndexedArray<SaveOrder, kMaxSaveRows, SaveRow> orders_{};
    SavePlan plan_{};
    SavePath pak_save_{};
    SaveAttach::Planned outbox_{};
    infra::OptRef<svc::IStorageBackend> store_port_;
};

}
