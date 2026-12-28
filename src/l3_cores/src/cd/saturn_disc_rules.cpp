// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/cd/saturn_disc_rules.h"

#include <array>
#include <cstddef>

#include "cores/cd/saturn_game_id.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "svc/disc/disc_ask.h"
#include "svc/disc/disc_geometry.h"
#include "svc/disc/disc_reader.h"
#include "svc/disc/track.h"

namespace mister::cores::cd {

svc::disc::DiscIdentity SaturnDiscRules::identify(
    const svc::disc::DiscGeometry& disc,
    svc::disc::IDiscReader& reader
) const noexcept {
    constexpr std::size_t kSyncAndHeader = 16;
    const svc::disc::Toc& toc = disc.toc;
    if (toc.last == svc::TrackCount{})
        return {};
    const bool cooked = toc.tracks[svc::TrackIndex{}].sector_size == svc::disc::kUserDataBytes;
    std::array<std::byte, svc::disc::kRawFrameBytes> sector{};
    const std::span<std::byte> want = std::span(sector).first(
        cooked ? svc::disc::kUserDataBytes : svc::disc::kRawFrameBytes
    );
    const auto got = reader.read_form(
        cooked ? svc::disc::DiscForm::UserData : svc::disc::DiscForm::RawFrame,
        proto::Lba{0},
        want
    );
    if (!got || got->size() < want.size())
        return {};
    const std::span<const std::byte, kSaturnBootHeaderBytes> header = cooked
        ? std::span<const std::byte>(sector).first<kSaturnBootHeaderBytes>()
        : std::span<const std::byte>(sector).subspan<kSyncAndHeader, kSaturnBootHeaderBytes>();
    return {.id = saturn_game_id(infra::byte_cast<const std::uint8_t>(header))};
}

}
