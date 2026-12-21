// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "cores/core_profile.h"
#include "cores/manifests/archie.h"
#include "cores/manifests/atari8.h"
#include "cores/manifests/megacd.h"
#include "cores/manifests/megadrive.h"
#include "cores/manifests/minimig.h"
#include "cores/manifests/n64.h"
#include "cores/manifests/neogeo.h"
#include "cores/manifests/pce.h"
#include "cores/manifests/psx.h"
#include "cores/manifests/saturn.h"
#include "cores/manifests/snes.h"
#include "cores/manifests/st.h"
#include "cores/manifests/threedo.h"
#include "cores/manifests/x86.h"
#include "reactor/link_decoder_decl.h"

namespace mister::cores {

struct DocCensus {
    const CoreProfile& profile;
    std::span<const reactor::LinkDecoderDecl> rows;
};

inline constexpr auto kMegaCdDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"megacd.cmd_edge",
     reactor::Cause::Ring,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
    {"megacd.service_tick",
     reactor::Cause::Blk,
     nullptr,
     std::chrono::milliseconds{10},
     reactor::RoundClaim::Always},
});

inline constexpr auto kPceCdDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"pcecd.cmd_edge",
     reactor::Cause::Ring,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
    {"pcecd.service_tick",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{13},
     reactor::RoundClaim::Always},
});

inline constexpr auto kPsxDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"psx.sector_kick",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
});

inline constexpr auto kAtariStDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"st.acsi_poll",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{1},
     reactor::RoundClaim::Always},
});

inline constexpr auto kX86DocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"x86.bus_poll",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{1},
     reactor::RoundClaim::Always},
});

inline constexpr auto kArchieDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"archie.ide_poll",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{1},
     reactor::RoundClaim::Always},
});

inline constexpr auto kThreeDoDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"3do.cmd_edge",
     reactor::Cause::Ring,
     nullptr,
     std::chrono::milliseconds{3},
     reactor::RoundClaim::Always},
    {"3do.service_tick",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{3},
     reactor::RoundClaim::Always},
});

inline constexpr auto kSnesDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"snes.mailbox",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
});

inline constexpr auto kSgbDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"sgb.mailbox",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
});

inline constexpr auto kMegaDriveDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"megadrive.mdp_tick",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{5},
     reactor::RoundClaim::Always},
});

inline constexpr auto kN64DocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"n64.cheat_tick",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{16},
     reactor::RoundClaim::Always},
});

inline constexpr auto kSaturnDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"saturn.cmd_edge",
     reactor::Cause::Ring,
     nullptr,
     std::chrono::milliseconds{1},
     reactor::RoundClaim::Always},
    {"saturn.service_tick",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{1},
     reactor::RoundClaim::Always},
});

inline constexpr auto kNeoGeoDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"neogeo.cmd_edge",
     reactor::Cause::Ring,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
    {"neogeo.service_tick",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{1},
     reactor::RoundClaim::Always},
});

inline constexpr auto kAtari800DocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"atari800.mailbox",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
});
inline constexpr auto kAtari5200DocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"atari5200.mailbox",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
});

inline constexpr auto kMinimigDocRows = std::to_array<reactor::LinkDecoderDecl>({
    {"minimig.disk_poll",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{1},
     reactor::RoundClaim::Always},
    {"minimig.mailbox",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
});

inline constexpr auto kDocCensus = std::to_array<DocCensus>({
    {manifests::kMegaCd, kMegaCdDocRows},
    {manifests::kPceCd, kPceCdDocRows},
    {manifests::kPsx, kPsxDocRows},
    {manifests::kSnes, kSnesDocRows},
    {manifests::kSgb, kSgbDocRows},
    {manifests::kAtariSt, kAtariStDocRows},
    {manifests::kThreeDo, kThreeDoDocRows},
    {manifests::kMegaDrive, kMegaDriveDocRows},
    {manifests::kN64, kN64DocRows},
    {manifests::kSaturn, kSaturnDocRows},
    {manifests::kNeoGeo, kNeoGeoDocRows},
    {manifests::kAtari800, kAtari800DocRows},
    {manifests::kAtari5200, kAtari5200DocRows},
    {manifests::kAo486, kX86DocRows},
    {manifests::kPcxt, kX86DocRows},
    {manifests::kPcxtEga, kX86DocRows},
    {manifests::kTandy1000, kX86DocRows},
    {manifests::kPcjr, kX86DocRows},
    {manifests::kMinimig, kMinimigDocRows},
    {manifests::kArchie, kArchieDocRows},
});

namespace detail {

consteval bool keys_are_distinct() {
    for (std::size_t i = 0; i < kDocCensus.size(); ++i) {
        for (std::size_t j = i + 1; j < kDocCensus.size(); ++j) {
            if (&kDocCensus[i].profile == &kDocCensus[j].profile)
                return false;
        }
    }
    return true;
}

consteval bool keys_ship_rows() {
    for (const DocCensus& d : kDocCensus) {
        if (d.profile.services.empty() || d.rows.empty())
            return false;
    }
    return true;
}

}

static_assert(
    detail::keys_are_distinct(),
    "one document table per profile: a repeated key makes the census join ambiguous"
);
static_assert(
    detail::keys_ship_rows(),
    "a doc key names a profile that ships census rows and carries rows of its own"
);

[[nodiscard]] constexpr std::span<const DocCensus> doc_census() noexcept {
    return kDocCensus;
}

}
