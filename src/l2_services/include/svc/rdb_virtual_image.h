// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <span>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/disk_geometry.h"
#include "svc/disk_image.h"
#include "svc/rdb_blocks.h"

namespace mister::svc {

class RdbVirtualImage final : public IDiskImage {
    TASTY_SEAT_RESIDENT(Io);

public:
    [[nodiscard]] static std::unique_ptr<IDiskImage> wrap(
        std::unique_ptr<IDiskImage> inner,
        proto::BlockCount header,
        const DiskGeometry& drive,
        RdbUnit unit
    );

    [[nodiscard]] FileSize size() const noexcept override;
    [[nodiscard]] bool writable() const noexcept override;
    [[nodiscard]] Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) override;

    [[nodiscard]] Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) override;

private:
    RdbVirtualImage(
        std::unique_ptr<IDiskImage> inner,
        proto::BlockCount header,
        const DiskGeometry& drive,
        RdbUnit unit
    ) noexcept
        : inner_(std::move(inner)),
          header_(header),
          drive_(drive),
          unit_(unit) {}

    [[nodiscard]] bool in_header(proto::FileOffset at) const noexcept;

    [[nodiscard]] proto::FileOffset inner_at(proto::FileOffset at) const noexcept;

    std::unique_ptr<IDiskImage> inner_;
    proto::BlockCount header_;
    DiskGeometry drive_;
    RdbUnit unit_;
};

}
