// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <memory>

#include "cores/companion_load.h"
#include "cores/core_grant.h"
#include "cores/core_profile.h"
#include "cores/core.h"
#include "cores/mailbox_census_rows.h"
#include "cores/mailbox_servant_row.h"
#include "cores/snes/msu_wire.h"
#include "cores/snes/snes_msu_decl.h"
#include "proto/mailbox_programme.h"

namespace mister::cores {
class ILoader;
struct LoaderContext;
}

namespace mister::cores::manifests {

extern const CoreProfile kSnes;

inline constexpr auto kSnesServices = std::to_array<LinkDecoderDecl>({
    {
        "snes.mailbox",
        reactor::Cause::Tick,
        &kMailboxTick<kSnes>,
        reactor::kEveryRound,
        RoundClaim::Never,
    },
});

using snes::kSnesMailbox;
using snes::kSnesMailboxFrame;
using snes::kSnesWindows;

inline constexpr auto kSnesStartAssets = stock_start_chain("SNES");

inline constexpr CoreProfile kSnes{
    .kind = CoreKind::Snes,
    .name = "SNES",
    .rbf = "",
    .services = kSnesServices,
    .slots = {},
    .boot_assets = {},
    .start_assets = kSnesStartAssets,
    .start = StartRule::Assets,
    .signatures = {},
    .tasty_playable = true,
    .windows = kSnesWindows,
    .host = {.serial_sni = true},

    .grants = {Grant::Mailbox},
};

extern const CoreProfile kSgb;

inline constexpr auto kSgbServices = std::to_array<LinkDecoderDecl>({
    {
        "sgb.mailbox",
        reactor::Cause::Tick,
        &kMailboxTick<kSgb>,
        reactor::kEveryRound,
        RoundClaim::Never,
    },
});

inline constexpr proto::MailboxProgramme kSgbMailbox = kSnesMailbox;

inline constexpr auto kSgbWindows = std::to_array<CoreWindowDecl>({
    {.region = {snes::msu::kTrackOffset, 0u, "sgb-msu-data"}, .feeds_pcm = false},
});

inline constexpr CoreProfile kSgb{
    .kind = CoreKind::Sgb,
    .name = "SGB",
    .rbf = "",
    .services = kSgbServices,
    .slots = {},
    .boot_assets = {},
    .signatures = {},
    .windows = kSgbWindows,
    .undeclared_start_mount = StartMount::Unmodelled,

    .grants = {Grant::Mailbox},
};

std::unique_ptr<Core> make_snes(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<ILoader> make_snes_loader(const LoaderContext& ctx);

std::unique_ptr<Core> make_sgb(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<ICompanion> make_msu_companion(const svc::Vfs& vfs);

std::unique_ptr<IMailboxServant> make_msu_servant(const ServantGrant& g);
inline constexpr MailboxServantRow kMsuServant{.id = ServantId::Msu1, .make = &make_msu_servant};

}
