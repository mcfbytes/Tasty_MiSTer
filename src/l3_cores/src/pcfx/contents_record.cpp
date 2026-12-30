// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/pcfx/contents_record.h"

#include <span>

#include "cores/cd_msf.h"
#include "cores/pcfx/pcfx_block.h"
#include "cores/types.h"
#include "infra/message_sum.h"
#include "svc/disc/track.h"
#include "svc/msf.h"
#include "svc/types.h"

namespace mister::cores::pcfx {
namespace {

constexpr std::size_t kRowBytes = 4;
enum class Table : std::uint16_t {
    Starts = 4,
    Index0s = 512,
};
constexpr std::size_t kMode2Bitmap = 408;
constexpr std::size_t kLeadOutRow = 100;
constexpr std::uint8_t kDataTrack = 0x04;
constexpr unsigned kBitsPerByte = 8;

using Row = std::span<std::uint8_t, kRowBytes>;

[[nodiscard]] Row row_of(std::span<std::uint8_t> record, Table table, std::size_t t) {
    return record.subspan(infra::ordinal(table) + t * kRowBytes).first<kRowBytes>();
}

void put_msf(Row row, proto::Lba absolute) {
    const svc::Msf at = HeadLba::of(absolute).msf();
    row[0] = at.f;
    row[1] = at.s;
    row[2] = at.m;
}

}

std::vector<std::uint8_t> contents_record(const svc::disc::DiscGeometry& disc) {
    std::vector<std::uint8_t> record(kRecordBytes);
    const svc::TrackCount tracks = disc.toc.last;
    if (!disc.mounted || tracks.empty())
        return record;
    const std::span<std::uint8_t> out(record);
    out[0] = 1;
    tracks.store_byte(out.subspan<1, 1>());
    out[2] = 1;
    std::size_t t = 1;
    tracks.for_each_index([&](svc::TrackIndex i) {
        const svc::disc::Track& track = disc.toc.tracks[i];
        const Row start = row_of(out, Table::Starts, t);
        put_msf(start, absolute_lba(track.start));
        if (track.type != svc::disc::TrackType::Cdda)
            start.back() = kDataTrack;
        if (track.type == svc::disc::TrackType::Mode2) {
            std::uint8_t& bits = out[kMode2Bitmap + t / kBitsPerByte];
            bits = static_cast<std::uint8_t>(bits | (1u << (t % kBitsPerByte)));
        }

        const bool chd_first = i == svc::TrackIndex{} && disc.chd_hunk_bytes() != 0;
        if (!chd_first)
            put_msf(row_of(out, Table::Index0s, t), absolute_lba(index0_of(track)));
        ++t;
    });

    put_msf(
        row_of(out, Table::Starts, kLeadOutRow),
        absolute_lba(disc.toc.tracks[tracks.last_index()].end)
    );
    return record;
}

}
