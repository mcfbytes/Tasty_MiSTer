// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/block_geometry.h"
#include "proto/media_access.h"
#include "proto/save_stage.h"
#include "proto/types.h"
#include "svc/card_writer.h"
#include "svc/disk_format_row.h"
#include "svc/disk_image.h"
#include "svc/file.h"
#include "svc/mount_refusal.h"
#include "svc/slot_path.h"
#include "svc/storage_backend.h"

namespace mister::svc {

class Vfs;
class SaveStageKeeper;
class ITrackImage;

class FileSlotBackend final : public IStorageBackend, public ISaveBackend, public ITrackBackend {
    TASTY_SEAT_RESIDENT(Io);

public:
    FileSlotBackend(const Vfs& vfs, SaveStageKeeper& keeper, MountRefusalCell& refusals) noexcept;
    FileSlotBackend(const FileSlotBackend&) = delete;
    FileSlotBackend& operator=(const FileSlotBackend&) = delete;
    FileSlotBackend(FileSlotBackend&&) = delete;
    FileSlotBackend& operator=(FileSlotBackend&&) = delete;
    ~FileSlotBackend() override = default;

    [[nodiscard]] Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) override;
    [[nodiscard]] Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) override;
    [[nodiscard]] Ex<proto::FileSize> open_extent(
        proto::SlotIndex slot,
        const BlockCtl::StorageOrder& order
    ) override;

    [[nodiscard]] Ex<proto::FileSize> open_save_extent(
        proto::SlotIndex slot,
        const BlockCtl::StorageOrder& order,
        infra::OptRef<const BlankSaveSpec> blank
    ) override;

    [[nodiscard]] Ex<proto::FileSize> create(std::span<const std::byte> first) override;
    [[nodiscard]] Ex<void> flush() override;

    [[nodiscard]] proto::TrackShape track_shape() const noexcept override;
    [[nodiscard]] Ex<infra::ByteCount> read_track(
        const proto::TrackShape::Ask& ask,
        std::span<std::byte> dst
    ) override;
    [[nodiscard]] Ex<void> write_track(
        const proto::TrackShape::Ask& ask,
        std::span<const std::byte> src
    ) override;

    [[nodiscard]] ITrackBackend* track_capability() noexcept override {
        TASTY_SEAT_BODY(FileSlotBackend);
        return this;
    }

    [[nodiscard]] ISaveBackend* save_capability() noexcept override {
        TASTY_SEAT_BODY(FileSlotBackend);
        return this;
    }

    void release(proto::SlotIndex slot) noexcept override;

    [[nodiscard]] proto::MediaAccess media_access() const noexcept override;

private:
    class ISlotFile {
    public:
        [[nodiscard]] virtual Ex<infra::ByteCount> read_at(
            proto::FileOffset at,
            std::span<std::byte> dst
        ) = 0;
        [[nodiscard]] virtual Ex<infra::ByteCount> write_at(
            proto::FileOffset at,
            std::span<const std::byte> src
        ) = 0;
        [[nodiscard]] virtual Ex<proto::FileSize> create(std::span<const std::byte> first) = 0;
        [[nodiscard]] virtual Ex<void> flush() = 0;

        [[nodiscard]] virtual infra::OptRef<ITrackImage> track_image() const noexcept { return {}; }

        [[nodiscard]] virtual proto::MediaAccess access() const noexcept = 0;
        virtual void close() noexcept = 0;

    protected:
        ISlotFile() = default;
        ISlotFile(const ISlotFile&) = default;
        ISlotFile& operator=(const ISlotFile&) = default;
        ~ISlotFile() = default;
    };

    class InPlace final : public ISlotFile {
        TASTY_SEAT_RESIDENT(Io);

    public:
        explicit InPlace(const Vfs& vfs) noexcept : vfs_(vfs), card_(vfs) {}

        [[nodiscard]] bool take_path(const BlockCtl::StorageOrder& order) noexcept;

        [[nodiscard]] std::string_view path() const noexcept { return path_.view(); }

        void make_parent();

        [[nodiscard]] Ex<proto::FileSize> open_file();

        void counted_by(SaveStageKeeper& keeper) noexcept;

        [[nodiscard]] Ex<infra::ByteCount> read_at(
            proto::FileOffset at,
            std::span<std::byte> dst
        ) override;
        [[nodiscard]] Ex<infra::ByteCount> write_at(
            proto::FileOffset at,
            std::span<const std::byte> src
        ) override;
        [[nodiscard]] Ex<proto::FileSize> create(std::span<const std::byte> first) override;
        [[nodiscard]] Ex<void> flush() override;
        [[nodiscard]] proto::MediaAccess access() const noexcept override;
        void close() noexcept override;

    private:
        const Vfs& vfs_;
        CardWriter card_;
        proto::MediaAccess access_ = proto::MediaAccess::ReadWrite;
        SlotPathText path_{};
        std::unique_ptr<IFile> file_{};
        infra::OptRef<SaveStageKeeper> counted_by_{};
    };

    class Coded final : public ISlotFile {
        TASTY_SEAT_RESIDENT(Io);

    public:
        explicit Coded(const Vfs& vfs) noexcept : vfs_(vfs), card_(vfs) {}

        [[nodiscard]] Ex<proto::FileSize> open(
            std::string_view path,
            std::span<const DiskFormatRow> rows
        );

        [[nodiscard]] Ex<infra::ByteCount> read_at(
            proto::FileOffset at,
            std::span<std::byte> dst
        ) override;
        [[nodiscard]] Ex<infra::ByteCount> write_at(
            proto::FileOffset at,
            std::span<const std::byte> src
        ) override;
        [[nodiscard]] Ex<proto::FileSize> create(std::span<const std::byte> first) override;
        [[nodiscard]] Ex<void> flush() override;
        [[nodiscard]] infra::OptRef<ITrackImage> track_image() const noexcept override;
        [[nodiscard]] proto::MediaAccess access() const noexcept override;
        void close() noexcept override;

    private:
        const Vfs& vfs_;
        CardWriter card_;
        std::unique_ptr<IDiskImage> image_{};
    };

    class Staged final : public ISlotFile {
        TASTY_SEAT_RESIDENT(Io);

    public:
        explicit Staged(SaveStageKeeper& keeper) noexcept : keeper_(keeper) {}

        void hold(proto::StageKey key) noexcept;

        [[nodiscard]] bool outgrown(const Error& e) const noexcept;

        [[nodiscard]] Ex<void> demote();

        [[nodiscard]] Ex<infra::ByteCount> read_at(
            proto::FileOffset at,
            std::span<std::byte> dst
        ) override;
        [[nodiscard]] Ex<infra::ByteCount> write_at(
            proto::FileOffset at,
            std::span<const std::byte> src
        ) override;
        [[nodiscard]] Ex<proto::FileSize> create(std::span<const std::byte> first) override;
        [[nodiscard]] Ex<void> flush() override;
        [[nodiscard]] proto::MediaAccess access() const noexcept override;
        void close() noexcept override;

    private:
        SaveStageKeeper& keeper_;
        std::optional<proto::StageKey> key_{};
    };

    enum class Serves : std::uint8_t { InPlace, Coded, Staged };

    [[nodiscard]] ISlotFile& serving_() noexcept;
    [[nodiscard]] const ISlotFile& serving_() const noexcept;

    void close_() noexcept;

    [[nodiscard]] Ex<infra::ByteCount> write_slot_(
        proto::FileOffset at,
        std::span<const std::byte> src
    );
    [[nodiscard]] Ex<infra::ByteCount> demote_(
        proto::FileOffset at,
        std::span<const std::byte> src
    );

    SaveStageKeeper& keeper_;
    MountRefusalCell& refusals_;
    InPlace in_place_;
    Coded coded_;
    Staged staged_;
    Serves serves_ = Serves::InPlace;
};

using SaveSlotBackends = std::array<FileSlotBackend, proto::kBlockSlots>;
[[nodiscard]] SaveSlotBackends make_save_slot_backends(
    const Vfs& vfs,
    SaveStageKeeper& keeper,
    MountRefusalCell& refusals
) noexcept;

}
