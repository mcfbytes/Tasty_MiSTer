// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/picture_place.h"

#include <algorithm>

#include "infra/endian.h"

namespace mister::svc::video {

namespace {

constexpr std::size_t kHalf = sizeof(std::uint16_t);
constexpr std::size_t kWhole = sizeof(std::uint32_t);

enum RecordAt : std::size_t {
    kMode = 0,
    kRight = 4,
    kLeft = 6,
    kBottom = 8,
    kTop = 10,
    kRest = 12
};

static_assert(kRest + kWhole == PicturePlaces::kRecordBytes);

template <std::size_t N>
std::span<const std::byte, N> field(std::span<const std::byte> record, RecordAt at) noexcept {
    return record.subspan(at).first<N>();
}

template <std::size_t N>
std::span<std::byte, N> field(std::span<std::byte> record, RecordAt at) noexcept {
    return record.subspan(at).first<N>();
}

}

PicturePlaces PicturePlaces::decode(std::span<const std::byte> file) noexcept {
    Blob whole{};
    std::ranges::copy(file.first(std::min(file.size(), whole.size())), whole.begin());
    PicturePlaces out{};
    std::span<const std::byte> rest{whole};
    for (Record& r : out.records_) {
        const std::span<const std::byte> at = rest.first(kRecordBytes);
        r.mode = PlaceMode::load_le(field<kWhole>(at, kMode));
        r.edges = {
            .left = hal::LinkWord::load_le(field<kHalf>(at, kLeft)),
            .right = hal::LinkWord::load_le(field<kHalf>(at, kRight)),
            .top = hal::LinkWord::load_le(field<kHalf>(at, kTop)),
            .bottom = hal::LinkWord::load_le(field<kHalf>(at, kBottom))
        };
        r.reserved = infra::load_le<std::uint32_t>(field<kWhole>(at, kRest));
        rest = rest.subspan(kRecordBytes);
    }
    return out;
}

PicturePlaces::Blob PicturePlaces::encode() const noexcept {
    Blob out{};
    std::span<std::byte> rest{out};
    for (const Record& r : records_) {
        const std::span<std::byte> at = rest.first(kRecordBytes);
        r.mode.store_le(field<kWhole>(at, kMode));
        r.edges.left.store_le(field<kHalf>(at, kLeft));
        r.edges.right.store_le(field<kHalf>(at, kRight));
        r.edges.top.store_le(field<kHalf>(at, kTop));
        r.edges.bottom.store_le(field<kHalf>(at, kBottom));
        infra::store_le<std::uint32_t>(field<kWhole>(at, kRest), r.reserved);
        rest = rest.subspan(kRecordBytes);
    }
    return out;
}

std::optional<PictureEdges> PicturePlaces::find(PlaceMode mode) const noexcept {
    if (mode.empty())
        return std::nullopt;
    const auto at = std::ranges::find(records_, mode, &Record::mode);
    if (at == records_.end())
        return std::nullopt;
    return at->edges;
}

bool PicturePlaces::store(PlaceMode mode, PictureEdges edges) noexcept {
    if (mode.empty())
        return false;
    bool stored = false;
    for (Record& r : records_) {
        if (r.mode != mode)
            continue;
        r.edges = edges;
        stored = true;
    }
    if (stored)
        return true;
    const auto unused = std::ranges::find_if(records_, &PlaceMode::empty, &Record::mode);
    if (unused == records_.end())
        return false;
    unused->mode = mode;
    unused->edges = edges;
    return true;
}

}
