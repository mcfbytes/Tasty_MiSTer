// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/mounted_caps.h"

#include <array>
#include <cstddef>
#include <optional>

#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/disk_format_pick.h"
#include "svc/file.h"
#include "svc/gcr.h"
#include "svc/t64.h"
#include "svc/vfs.h"

namespace mister::svc {

namespace {

[[nodiscard]] GcrCaps raw_caps(std::string_view path) noexcept {
    return infra::ieq(infra::extension_bare(path), "d81") ? GcrCaps::kSectors1581 : GcrCaps{};
}

[[nodiscard]] Ex<std::optional<GcrCaps>> track_caps(IFile& file, proto::FileSize size) {
    std::array<std::byte, gcr::kHeaderBytes> head{};
    const auto got = file.read_at(proto::kFileStart, head);
    if (!got)
        return std::unexpected(got.error());
    return gcr::image_caps(
        GcrLayout::Tracks,
        size,
        got->first_in(std::span<const std::byte>(head))
    );
}

}

[[nodiscard]] Ex<GcrCaps> mounted_caps(
    const Vfs& vfs,
    std::string_view path,
    std::span<const DiskFormatRow> rows
) {
    auto file = vfs.open(path, OpenMode::Read);
    if (!file)
        return std::unexpected(file.error());
    const Ex<DiskFormatPick> pick = DiskFormatPick::of(**file, path, rows);
    if (!pick)
        return std::unexpected(pick.error());
    Ex<std::optional<GcrCaps>> caps{};
    switch (pick->row.codec) {
        case DiskCodec::GcrSectors:
            caps = gcr::image_caps(GcrLayout::Sectors, pick->size, {});
            break;
        case DiskCodec::T64:

            caps = gcr::image_caps(GcrLayout::Sectors, t64::kImageBytes, {});
            break;
        case DiskCodec::GcrTracks:
            caps = track_caps(**file, pick->size);
            break;
        case DiskCodec::Raw:
            return raw_caps(path);
        case DiskCodec::Nib:
        case DiskCodec::NibProDos:
        case DiskCodec::Woz525:
        case DiskCodec::Woz35:
        case DiskCodec::ProDosBlocks:
        case DiskCodec::Atx:
        case DiskCodec::Adf:
        case DiskCodec::TrdScl:
        case DiskCodec::TrdFdi:
        case DiskCodec::TrdUdi:
        case DiskCodec::kCount:
            return GcrCaps{};
    }
    if (!caps)
        return std::unexpected(caps.error());
    if (!*caps)
        return std::unexpected(pick->size.refusal(Errc::bad_format, ERR_SITE()));
    return **caps;
}

}
