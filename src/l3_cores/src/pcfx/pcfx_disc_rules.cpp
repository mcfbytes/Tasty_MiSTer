// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/pcfx/pcfx_disc_rules.h"

#include <algorithm>
#include <cstddef>
#include <optional>

#include "cores/pcfx/pcfx_block.h"
#include "infra/byte_view.h"
#include "infra/opt_ref.h"
#include "svc/disc/disc_ask.h"
#include "svc/disc/disc_reader.h"
#include "svc/disc/sector_header.h"
#include "svc/disc/track.h"
#include "svc/msf.h"
#include "svc/types.h"

namespace mister::cores::pcfx {
namespace {

using svc::disc::SectorHeader;
using svc::disc::Track;

[[nodiscard]] infra::OptRef<const Track> track_at(
    const svc::disc::DiscGeometry& disc,
    proto::Lba lba
) noexcept {
    infra::OptRef<const Track> found{};
    if (!disc.mounted)
        return found;
    disc.toc.last.for_each_index([&](svc::TrackIndex i) {
        const Track& t = disc.toc.tracks[i];
        if (index0_of(t) <= lba && lba < t.end)
            found = infra::OptRef<const Track>{t};
    });
    return found;
}

}

proto::BlockSize PcfxDiscRules::block_size() const noexcept {
    return kBlockSize;
}

void PcfxDiscRules::fill(
    const svc::disc::DiscGeometry& disc,
    svc::disc::IDiscReader& reader,
    proto::Lba lba,
    std::span<std::uint8_t> out
) const noexcept {
    std::ranges::fill(out, std::uint8_t{0});
    const std::optional<proto::Lba> at = program_lba(lba);
    if (!at)
        return;
    const infra::OptRef<const Track> track = track_at(disc, *at);
    if (!track)
        return;

    if (*at < track->start && track->pregap_in_file == proto::BlockCount{})
        return;
    const std::span<std::byte> block = infra::byte_cast<std::byte>(out);
    if (!reader.read_form(svc::disc::DiscForm::FullFrame, *at, block)) {
        std::ranges::fill(out, std::uint8_t{0});
        return;
    }
    if (track->sector_size == kSectorBytes)
        return;

    SectorHeader{
        .position = svc::Msf::of_lba_bcd_masked(lba),
        .mode = track->type == svc::disc::TrackType::Mode2 ? SectorHeader::Mode::Mode2
                                                           : SectorHeader::Mode::Mode1
    }
        .write(block.first<SectorHeader::kBytes>());
}

}
