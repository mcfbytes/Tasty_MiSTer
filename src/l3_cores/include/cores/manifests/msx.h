// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <memory>

#include "cores/core.h"
#include "cores/core_grant.h"
#include "cores/core_init_step.h"
#include "cores/core_profile.h"
#include "cores/generic_profile.h"
#include "cores/mailbox_census_rows.h"
#include "cores/mailbox_servant_row.h"
#include "cores/msx/msx_save_names.h"
#include "infra/prelude.h"
#include "svc/gcr_format_rows.h"

namespace mister::cores::manifests {

extern const CoreProfile kMsx;

inline constexpr auto kMsxServices = std::to_array<LinkDecoderDecl>({
    {
        "msx.mailbox",
        reactor::Cause::Tick,
        &kMailboxTick<kMsx>,
        std::chrono::milliseconds{100},
        RoundClaim::Never,
    },
});

[[nodiscard]] Ex<void> send_save_hello(proto::link::Wire& wire, CoreInitContext& ctx);

inline constexpr auto kMsxInit = std::to_array<CoreInitStep>({
    {.name = "msx.save_hello",
     .reg = FabricReg::None,
     .status = InitStatus::Satisfied,
     .phase = InitPhase::CompletionArm,
     .fn = &send_save_hello,
     .site = "MSX_MiSTer nvram_hps.sv: opcode 0x72 before the first file"},
});

inline constexpr CoreProfile kMsx{
    .kind = CoreKind::Msx,
    .name = "MSX",
    .rbf = "",
    .services = kMsxServices,
    .slots = detail::kNoSlots,
    .boot_assets = detail::kNoAssets,
    .signatures = detail::kNoSignatures,
    .init_additions = kMsxInit,
    .disk_formats = svc::kGcrFormatRows,
    .undeclared_role = SlotRole::Save,
    .grants = {Grant::Mailbox},
};

std::unique_ptr<Core> make_msx(const CoreProfile& p, const CoreGrant& g);
std::unique_ptr<IMailboxServant> make_msx_save_servant(const ServantGrant& g);

inline constexpr MailboxServantRow kMsxServant{
    .id = ServantId::MsxSaves,
    .make = &make_msx_save_servant,
    .tie = ServantTie::Core,
    .save_owners = msx::kSaveOwners
};

}
