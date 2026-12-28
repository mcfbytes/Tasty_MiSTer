// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "proto/media_access.h"
#include "proto/track_shape.h"
#include "proto/types.h"
#include "svc/block_ctl.h"

namespace mister::svc {

class ITrackBackend;
class ISaveBackend;
struct BlankSaveSpec;

class IStorageBackend {
public:
    virtual ~IStorageBackend() = default;

    [[nodiscard]] virtual Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) = 0;

    [[nodiscard]] virtual Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) = 0;

    [[nodiscard]] virtual Ex<proto::FileSize> open_extent(
        proto::SlotIndex slot,
        const BlockCtl::StorageOrder& order
    ) = 0;

    virtual void release(proto::SlotIndex slot) noexcept = 0;

    [[nodiscard]] virtual ITrackBackend* track_capability() noexcept { return nullptr; }

    [[nodiscard]] virtual ISaveBackend* save_capability() noexcept { return nullptr; }

    [[nodiscard]] virtual proto::MediaAccess media_access() const noexcept {
        return proto::MediaAccess::ReadWrite;
    }

    virtual void note_tag(proto::ImageTag) noexcept {}

protected:
    IStorageBackend() = default;
    IStorageBackend(const IStorageBackend&) = default;
    IStorageBackend& operator=(const IStorageBackend&) = default;
};

class ITrackBackend {
public:
    virtual ~ITrackBackend() = default;

    [[nodiscard]] virtual proto::TrackShape track_shape() const noexcept = 0;

    [[nodiscard]] virtual Ex<infra::ByteCount> read_track(
        const proto::TrackShape::Ask&,
        std::span<std::byte>
    ) = 0;

    [[nodiscard]] virtual Ex<void> write_track(
        const proto::TrackShape::Ask&,
        std::span<const std::byte>
    ) = 0;

protected:
    ITrackBackend() = default;
    ITrackBackend(const ITrackBackend&) = default;
    ITrackBackend& operator=(const ITrackBackend&) = default;
};

class ISaveBackend {
public:
    virtual ~ISaveBackend() = default;

    [[nodiscard]] virtual Ex<proto::FileSize> open_save_extent(
        proto::SlotIndex slot,
        const BlockCtl::StorageOrder& order,
        infra::OptRef<const BlankSaveSpec> blank
    ) = 0;

    [[nodiscard]] virtual Ex<proto::FileSize> create(std::span<const std::byte> first) = 0;

    [[nodiscard]] virtual Ex<void> flush() = 0;

protected:
    ISaveBackend() = default;
    ISaveBackend(const ISaveBackend&) = default;
    ISaveBackend& operator=(const ISaveBackend&) = default;
};

}
