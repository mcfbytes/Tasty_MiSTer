// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "cores/mac/mac_cd_ask.h"
#include "cores/mac/mac_cd_cdb.h"
#include "cores/mac/mac_cd_image.h"
#include "cores/mac/mac_cd_transport.h"
#include "cores/mount_reads.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/media_access.h"
#include "proto/types.h"
#include "svc/storage_backend.h"
#include "svc/vfs.h"

namespace mister::cores::mac {

class MacCdDrive final : public svc::IStorageBackend {
    TASTY_SEAT_RESIDENT(Io);

public:
    MacCdDrive(const svc::Vfs& vfs, infra::OptRef<MountReadsCell> reads) noexcept
        : image_(vfs, reads, McdaVersion::V2) {}

    MacCdDrive(const MacCdDrive&) = delete;
    MacCdDrive& operator=(const MacCdDrive&) = delete;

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
        const svc::BlockCtl::StorageOrder& order
    ) override;
    void release(proto::SlotIndex slot) noexcept override;

    [[nodiscard]] proto::MediaAccess media_access() const noexcept override {
        TASTY_SEAT_BODY(MacCdDrive);
        return proto::MediaAccess::ReadOnly;
    }

private:
    void frame_(std::span<std::byte> dst);
    void reply_(MacCdAsk ask, std::span<std::byte> dst) const;
    void order_(MacCdAsk ask, const MacCdCdb& cdb) noexcept;

    MacCdImage image_;
    MacCdTransport transport_;

    proto::BlockCount last_sectors_{};
};

}
