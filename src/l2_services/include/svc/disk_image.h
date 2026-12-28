// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "proto/types.h"
#include "svc/disk_format_row.h"
#include "svc/file.h"
#include "svc/vfs.h"

namespace mister::svc {

class CardWriter;
class ITrackImage;

class IDiskImage {
public:
    virtual ~IDiskImage() = default;

    [[nodiscard]] virtual FileSize size() const noexcept = 0;
    [[nodiscard]] virtual bool writable() const noexcept = 0;

    [[nodiscard]] virtual Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) = 0;
    [[nodiscard]] virtual Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) = 0;

    [[nodiscard]] virtual infra::OptRef<ITrackImage> track_image() noexcept { return {}; }

protected:
    IDiskImage() = default;
    IDiskImage(const IDiskImage&) = default;
    IDiskImage& operator=(const IDiskImage&) = default;
};

[[nodiscard]] Ex<std::vector<std::byte>> read_whole(IDiskImage& image);

[[nodiscard]] Ex<void> read_exact(
    IDiskImage& image,
    proto::FileOffset at,
    std::span<std::byte> dst
);

[[nodiscard]] Ex<void> write_all(
    IDiskImage& image,
    proto::FileOffset at,
    std::span<const std::byte> src
);

[[nodiscard]] Ex<std::unique_ptr<IDiskImage>> open_disk_image(
    const Vfs& vfs,
    std::string_view path,
    std::span<const DiskFormatRow> rows,
    OpenMode mode
);

[[nodiscard]] Ex<std::unique_ptr<IDiskImage>> open_disk_image(
    CardWriter& card,
    std::string_view path,
    std::span<const DiskFormatRow> rows
);

[[nodiscard]] Ex<std::unique_ptr<IDiskImage>> open_disk_image_as_permitted(
    const Vfs& vfs,
    CardWriter& card,
    std::string_view path,
    std::span<const DiskFormatRow> rows
);

}
