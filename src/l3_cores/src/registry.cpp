// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/registry.h"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "cores/core_window_grant.h"
#include "cores/doc_census.h"
#include "cores/file_slot.h"
#include "cores/generic_core.h"
#include "cores/option_row.h"
#include "cores/manifests/atari8.h"
#include "cores/manifests/megadrive.h"
#include "cores/manifests/minimig.h"
#include "cores/minimig/a2065_nic.h"
#include "cores/manifests/menu.h"
#include "cores/manifests/psx.h"
#include "cores/manifests/snes.h"
#include "cores/mra/arcade_core.h"
#include "cores/mra/arcade_manifest_role.h"
#include "cores/manifests/cdi.h"
#include "cores/manifests/mac.h"
#include "cores/mac/lc_ether_card.h"
#include "cores/mac/lc_ether_setup.h"
#include "cores/mac/quadra_ether_card.h"
#include "cores/mac/quadra_ether_setup.h"
#include "cores/mac/ring_ether_card.h"
#include "cores/mac/ring_ether_setup.h"
#include "cores/manifests/electron.h"
#include "cores/manifests/megacd.h"
#include "cores/manifests/n64.h"
#include "cores/manifests/neogeo.h"
#include "cores/manifests/pce.h"
#include "cores/manifests/pcfx.h"
#include "cores/manifests/saturn.h"
#include "cores/manifests/st.h"
#include "cores/manifests/threedo.h"
#include "cores/manifests/a2.h"

#include "cores/manifests/c128.h"
#include "cores/manifests/uneon.h"
#include "cores/manifests/x86.h"
#include "cores/manifests/archie.h"
#include "cores/archie/kart_controller.h"
#include "cores/minimig/amiga_keyboard.h"
#include "cores/input_sink.h"

#include "cores/manifests/c64.h"

#include "cores/manifests/zx81.h"
#include "cores/manifests/msx.h"
#include "cores/manifests/amstrad.h"
#include "hal/board_apertures.h"
#include "infra/ascii.h"
#include "proto/autosave_policy.h"
#include "proto/block_geometry.h"
#include "proto/disk_protocol_row.h"
#include "proto/lba_window_row.h"
#include "infra/indexed_array.h"

namespace mister::cores {
namespace {

constexpr auto kCoreTable = std::to_array<CoreFactory>({
    {.profile = manifests::kMenu, .make = &make_generic},
    {.profile = manifests::kMegaCd,
     .make = &manifests::make_megacd,
     .make_ladder = &manifests::make_megacd_ladder},
    {.profile = manifests::kPceCd,
     .make = &manifests::make_pcecd,
     .make_ladder = &manifests::make_pcecd_ladder},
    {.profile = manifests::kPsx,
     .make = &manifests::make_psx,
     .make_ladder = &manifests::make_psx_ladder},
    {.profile = manifests::kSnes,
     .make = &manifests::make_snes,
     .make_loader = &manifests::make_snes_loader,
     .derives_content = true,
     .make_companion = &manifests::make_msu_companion,
     .mailbox_servant = manifests::kMsuServant},
    {.profile = manifests::kSgb,
     .make = &manifests::make_sgb,
     .make_companion = &manifests::make_msu_companion,
     .mailbox_servant = manifests::kMsuServant},
    {.profile = manifests::kElectron,
     .make = &manifests::make_electron,
     .make_loader = &manifests::make_uef_loader,
     .derives_content = true},
    {.profile = manifests::kAtariSt,
     .make = &manifests::make_st,
     .make_ladder = &manifests::make_st_ladder,
     .make_loader = &manifests::make_st_loader,
     .disk_servants = manifests::kAtariStDiskServants},
    {.profile = manifests::kThreeDo,
     .make = &manifests::make_threedo,
     .make_ladder = &manifests::make_threedo_ladder},
    {.profile = manifests::kMegaDrive,
     .make = &manifests::make_megadrive,
     .pcm_source = manifests::kMdPlusSource},
    {.profile = manifests::kN64,
     .make = &manifests::make_n64,
     .make_loader = &manifests::make_n64_loader,
     .make_save_store = &manifests::make_n64_save_store},
    {.profile = manifests::kNeoGeo,
     .make = &manifests::make_neogeo,
     .make_ladder = &manifests::make_neogeo_ladder,
     .make_loader = &manifests::make_neogeo_loader},
    {.profile = manifests::kAo486,
     .make = &manifests::make_ao486,
     .make_ladder = &manifests::make_ao486_ladder,
     .make_loader = &manifests::make_ao486_loader,
     .disk_servants = manifests::kAo486DiskServants,
     .make_share_host = &manifests::make_ao486_share_host},
    {.profile = manifests::kPc110, .make = &make_generic},
    {.profile = manifests::kZ486, .make = &make_generic},
    {.profile = manifests::kZ386, .make = &make_generic},
    {.profile = manifests::kPcxt,
     .make = &manifests::make_pcxt,
     .make_ladder = &manifests::make_pcxt_ladder,
     .disk_servants = manifests::kPcxtDiskServants},
    {.profile = manifests::kTandy1000,
     .make = &manifests::make_pcxt,
     .make_ladder = &manifests::make_pcxt_ladder,
     .disk_servants = manifests::kPcxtDiskServants},
    {.profile = manifests::kPcjr,
     .make = &manifests::make_pcjr,
     .make_ladder = &manifests::make_pcjr_ladder,
     .disk_servants = manifests::kPcjrDiskServants},
    {.profile = manifests::kPcxtEga,
     .make = &manifests::make_pcxt,
     .make_ladder = &manifests::make_pcxt_ladder,
     .disk_servants = manifests::kPcxtDiskServants},
    {.profile = manifests::kPcat286,
     .make = &manifests::make_pcat286,
     .make_ladder = &manifests::make_pcat286_ladder,
     .disk_servants = manifests::kPcat286DiskServants},
    {.profile = manifests::kUneon, .make = &make_generic},
    {.profile = manifests::kSaturn,
     .make = &manifests::make_saturn,
     .make_ladder = &manifests::make_saturn_ladder},
    {.profile = manifests::kCdi,
     .make = &manifests::make_cdi,
     .make_ladder = &manifests::make_cdi_ladder},
    {.profile = manifests::kPcfx,
     .make = &manifests::make_pcfx,
     .make_ladder = &manifests::make_pcfx_ladder},
    {.profile = manifests::kArchie,
     .make = &manifests::make_archie,
     .make_ladder = &manifests::make_archie_ladder,
     .disk_servants = manifests::kArchieDiskServants},
    {.profile = manifests::kTk2000, .make = &make_generic},
    {.profile = manifests::kOric, .make = &make_generic},
    {.profile = manifests::kMacLc,
     .make = &manifests::make_mac,
     .slot_servants = manifests::kMacSlotServants,
     .make_nic = &mac::make_lc_ether_card,
     .nic_setup = infra::OptRef<const INicSetup>{mac::kLcEtherSetup}},
    {.profile = manifests::kMacPlus,
     .make = &manifests::make_mac,
     .slot_servants = manifests::kMacCdSlotServants},
    {.profile = manifests::kMacQuadra800,
     .make = &manifests::make_mac,
     .slot_servants = manifests::kMacCommandSlotServants,
     .make_nic = &mac::make_quadra_ether_card,
     .nic_setup = infra::OptRef<const INicSetup>{mac::kQuadraEtherSetup}},
    {.profile = manifests::kMacPpc7300,
     .make = &manifests::make_mac,
     .slot_servants = manifests::kMacCommandSlotServants,
     .make_nic = &mac::make_ring_ether_card,
     .nic_setup = infra::OptRef<const INicSetup>{mac::kRingEtherSetup}},
    {.profile = manifests::kLbMacTwo, .make = &make_generic},
    {.profile = manifests::kZx81,
     .make = &make_generic,
     .make_sidecar = &manifests::make_zx81_sidecars},
    {.profile = manifests::kAmstrad, .make = &make_generic},
    {.profile = manifests::kC128,
     .make = &manifests::make_c128,
     .make_loader = &manifests::make_c64_loader,
     .own_row_under_manifest = true},

    {.profile = mra::kArcadeProfile,
     .make = &mra::make_arcade,
     .manifest_doc = infra::OptRef<const IManifestDocRole>{mra::kMraRole}},
    {.profile = manifests::kAtari800,
     .make = &manifests::make_atari800,
     .make_loader = &manifests::make_atari800_loader,
     .mailbox_servant = manifests::kAtari800Servant},
    {.profile = manifests::kAtari5200,
     .make = &manifests::make_atari5200,
     .make_loader = &manifests::make_atari5200_loader,
     .mailbox_servant = manifests::kAtari5200Servant},
    {.profile = manifests::kMinimig,
     .make = &manifests::make_minimig,
     .make_ladder = &manifests::make_minimig_ladder,
     .disk_servants = manifests::kMinimigDiskServants,
     .make_nic = &minimig::make_a2065_nic,
     .make_share_host = &manifests::make_minimig_share_host},
    {.profile = manifests::kC64,
     .make = &manifests::make_c64,
     .make_loader = &manifests::make_c64_loader},
    {.profile = manifests::kAppleII, .make = &make_generic},
    {.profile = manifests::kAppleIIgs, .make = &make_generic},
    {.profile = manifests::kMsx,
     .make = &manifests::make_msx,
     .mailbox_servant = manifests::kMsxServant},
});

consteval bool every_row_makes_a_core() {
    for (const CoreFactory& f : kCoreTable)
        if (f.make == nullptr)
            return false;
    return true;
}

static_assert(every_row_makes_a_core(), "every registry row names a non-null CoreFactory::make");

constexpr bool row_answers(const CoreProfile& p, std::string_view name) {
    if (p.name.empty())
        return false;
    return infra::ieq(p.name, name) || (!p.alias.empty() && infra::ieq(p.alias, name));
}

consteval bool find_core_names_are_distinct() {
    for (std::size_t i = 0; i < kCoreTable.size(); ++i) {
        const CoreProfile& a = kCoreTable[i].profile;
        if (!a.alias.empty() && (a.name.empty() || infra::ieq(a.alias, a.name)))
            return false;
        for (std::size_t j = i + 1; j < kCoreTable.size(); ++j) {
            const CoreProfile& b = kCoreTable[j].profile;
            if (!a.name.empty() && row_answers(b, a.name))
                return false;
            if (!a.alias.empty() && row_answers(b, a.alias))
                return false;
        }
    }
    return true;
}

static_assert(
    find_core_names_are_distinct(),
    "no two named rows answer one CONF_STR name, case-folded: find_core takes the "
    "first, so a duplicate would make selection depend on row order"
);

consteval bool channel_rows_declare_no_save_slot() {
    for (const CoreFactory& f : kCoreTable) {
        if (!f.saves_by_channel())
            continue;
        for (const FileSlot& s : f.profile.slots)
            if (s.role == SlotRole::Save)
                return false;
    }
    return true;
}

static_assert(
    channel_rows_declare_no_save_slot(),
    "a row with a save channel declares no Save slot: its saves have one owner, the "
    "channel or the supervisor's save slots, never both"
);

consteval bool no_row_owns_uio() {
    for (const CoreFactory& f : kCoreTable)
        if (f.profile.selects.io == proto::SelectUse::CoreOwned)
            return false;
    return true;
}

static_assert(no_row_owns_uio(), "selects.io is never CoreOwned: UIO carries status and RTC words");

consteval bool nic_rows_have_a_starter() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.has_nic() && !f.has_ladder() && !f.nic_setup)
            return false;
        if (f.nic_setup && !f.has_nic())
            return false;
    }
    return true;
}

static_assert(
    nic_rows_have_a_starter(),
    "a make_nic row needs a ladder or a nic_setup to post Start, and only it names one"
);

consteval bool disk_rows_name_their_servants() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.profile.grants.has(Grant::Disk) != f.serves_disks())
            return false;
        if (f.serves_disks() && f.profile.disk_formats.empty())
            return false;
        for (std::size_t i = 0; i < f.disk_servants.size(); ++i) {
            const DiskServantRow& r = f.disk_servants[i];
            if (r.protocol == proto::DiskProtocol::None || r.make == nullptr)
                return false;

            if (proto::disk_protocol_row(r.protocol).protocol != r.protocol)
                return false;
            for (std::size_t j = i + 1; j < f.disk_servants.size(); ++j)
                if (f.disk_servants[j].protocol == r.protocol)
                    return false;
        }
    }
    return true;
}

static_assert(
    disk_rows_name_their_servants(),
    "a row grants Disk exactly when it declares disk servants: each names a protocol "
    "of the protocol table once with its factory, and the row declares the disk formats "
    "the servant opens"
);

consteval bool window_rows_are_joined() {
    for (const CoreFactory& f : kCoreTable) {
        const CoreProfile& p = f.profile;
        if (!proto::lba_windows_joined(p.lba_windows))
            return false;
        const auto shaped = [&p](proto::SlotIndex slot, proto::WindowShape shape) {
            for (const proto::LbaWindowRow& w : p.lba_windows)
                if (w.slot == slot && w.shape == shape)
                    return true;
            return false;
        };
        const auto served = [&f](proto::SlotIndex slot) {
            std::size_t rows = 0;
            for (const SlotServantRow& s : f.slot_servants)
                if (s.slot == slot)
                    ++rows;
            return rows;
        };
        for (const proto::LbaWindowRow& w : p.lba_windows)
            if (served(w.slot) != 1)
                return false;
        for (const SlotServantRow& s : f.slot_servants) {
            if (s.make == nullptr || !s.slot.in_block_slots())
                return false;
            bool windowed = false;
            for (const proto::LbaWindowRow& w : p.lba_windows)
                windowed = windowed || w.slot == s.slot;
            if (!windowed)
                return false;
        }
        for (std::size_t i = 0; i < p.control_slots.size(); ++i) {
            const ControlSlot& c = p.control_slots[i];
            if (c.subdir.empty() || !shaped(c.slot, proto::WindowShape::Rpc))
                return false;
            for (std::size_t j = i + 1; j < p.control_slots.size(); ++j)
                if (p.control_slots[j].slot == c.slot)
                    return false;
        }
        if (p.repulse.declared() && !shaped(p.repulse.slot, proto::WindowShape::Data))
            return false;
        if (f.serves_slots() != p.grants.has(Grant::Servants))
            return false;
        if (!f.serves_slots() && (!p.control_slots.empty() || p.repulse.declared()))
            return false;
    }
    return true;
}

static_assert(
    window_rows_are_joined(),
    "a row's LBA windows ascend and share no storage byte; a windowed slot has one "
    "servant row and a servant row a window; a control slot carries an Rpc window and "
    "a repulse rule a Data one; the Servants grant goes with exactly these rows"
);

consteval bool mirror_rows_are_joined() {
    for (const CoreFactory& f : kCoreTable) {
        const CoreProfile& p = f.profile;
        for (std::size_t i = 0; i < p.slots.size(); ++i) {
            const FileSlot& s = p.slots[i];
            if (!s.mirror)
                continue;
            if (!s.mirror->fits(p.windows))
                return false;
            if (disk_formats_of(p, s.index).empty())
                return false;
            if (!slot_service_serves(s.role) && !s.via_slot_service)
                return false;
            for (std::size_t j = i + 1; j < p.slots.size(); ++j) {
                const FileSlot& other = p.slots[j];
                if (other.mirror && s.mirror->overlaps(*other.mirror, p.windows))
                    return false;
            }
        }
    }
    return true;
}

static_assert(
    mirror_rows_are_joined(),
    "a slot's mirror names a declared window and lies inside it, a profile's mirrors "
    "do not alias, the slot's role reaches the save mount, and it opens under format "
    "rows"
);

consteval bool a_rows_disk_relays_share_the_token() {
    for (const CoreFactory& f : kCoreTable) {
        proto::DiskProtocolSet dealt{};
        for (const DiskServantRow& s : f.disk_servants) {
            if (!proto::DiskProtocolSet::addresses(s.protocol))
                return false;
            if (dealt.contains(s.protocol))
                return false;
            dealt = dealt.with(s.protocol);
        }
    }
    return true;
}

static_assert(
    a_rows_disk_relays_share_the_token(),
    "the disk relays deal their round token over the protocols a row declares as one "
    "set: each protocol once and each one the set can hold, so one relay writes a round"
);

consteval bool in_servant_set(ServantId id) {
    const infra::IndexedArray<bool, ServantId::kCount, ServantId> ids{};
    return ids.find(id).has_value();
}

consteval bool mailbox_rows_name_their_servants() {
    for (std::size_t i = 0; i < kCoreTable.size(); ++i) {
        const CoreFactory& f = kCoreTable[i];
        const MailboxServantRow& s = f.mailbox_servant;
        if (f.profile.grants.has(Grant::Mailbox) != s.declared())
            return false;
        if (s.declared() == (s.id == ServantId::None) || !in_servant_set(s.id))
            return false;
        if (s.declared() && (s.tie == ServantTie::Companion) != (f.make_companion != nullptr))
            return false;
        if (f.make_companion != nullptr && !s.declared())
            return false;
        if (s.save_owners && (s.tie == ServantTie::Companion || s.save_owners->file_of == nullptr))
            return false;
        for (std::size_t j = i + 1; j < kCoreTable.size(); ++j) {
            const MailboxServantRow& o = kCoreTable[j].mailbox_servant;
            if (s.declared() && o.id == s.id && o.make != s.make)
                return false;
        }
    }
    return true;
}

static_assert(
    mailbox_rows_name_their_servants(),
    "a row grants Mailbox exactly when it declares a mailbox servant under an id of "
    "the set; a companion's row declares one, tied to it, and a servant of the machine "
    "or of the core has no companion; only such a servant's core names its own saves, each "
    "by a function; one id has one factory"
);

consteval bool kinds_are_the_rows() {
    for (std::size_t i = 0; i < kCoreTable.size(); ++i) {
        if (kCoreTable[i].profile.kind == CoreKind::Generic)
            return false;
        for (std::size_t j = i + 1; j < kCoreTable.size(); ++j) {
            if (kCoreTable[i].profile.kind == kCoreTable[j].profile.kind)
                return false;
        }
    }
    return kCoreTable.size() + 1 == std::to_underlying(CoreKind::Count);
}

static_assert(
    kinds_are_the_rows(),
    "CoreKind must be exactly the registry rows plus Generic: an enumerator "
    "with no row is a name nothing can select, and a row sharing a kind is "
    "two factories for one discriminant"
);

consteval bool doc_census_keys_are_the_service_rows() {
    for (const CoreFactory& f : kCoreTable) {
        const std::size_t want = f.profile.services.empty() ? 0u : 1u;
        std::size_t hits = 0;
        for (const DocCensus& d : kDocCensus)
            hits += (d.kind == f.profile.kind) ? 1u : 0u;
        if (hits != want)
            return false;
    }
    for (const DocCensus& d : kDocCensus) {
        std::size_t hits = 0;
        for (const CoreFactory& f : kCoreTable)
            hits += (f.profile.kind == d.kind) ? 1u : 0u;
        if (hits != 1)
            return false;
    }
    return true;
}

static_assert(
    doc_census_keys_are_the_service_rows(),
    "the document census keys exactly the registry rows that ship census rows: a "
    "service row without a doc table is drift, and a doc key with no row is too"
);

consteval bool census_names_agree(const char* a, const char* b) {
    if (a == nullptr || b == nullptr)
        return a == b;
    return std::string_view{a} == std::string_view{b};
}

consteval bool doc_census_content_is_the_service_rows() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.profile.services.empty())
            continue;
        for (const DocCensus& d : kDocCensus) {
            if (d.kind != f.profile.kind)
                continue;
            if (d.rows.size() != f.profile.services.size())
                return false;
            for (std::size_t i = 0; i < d.rows.size(); ++i) {
                const LinkDecoderDecl& a = f.profile.services[i];
                const LinkDecoderDecl& b = d.rows[i];
                if (!census_names_agree(a.name, b.name)
                    || a.cause != b.cause
                    || a.period != b.period
                    || a.round_claim != b.round_claim) {
                    return false;
                }
            }
        }
    }
    return true;
}

static_assert(
    doc_census_content_is_the_service_rows(),
    "a document census table equals its profile's services row for row, in order: a "
    "drifted name, cause, period or round claim is a build error here"
);

consteval bool option_tables_fit_the_crossing() {
    for (const CoreFactory& f : kCoreTable) {
        const CoreProfile& p = f.profile;
        if (p.option_rows.size() > kMaxOptionRows)
            return false;
        if (p.option_pages.size() > kMaxOptionPages)
            return false;
        for (const std::string_view title : p.option_pages) {
            if (title.size() > kOptionTitleChars)
                return false;
        }
    }
    return true;
}

static_assert(
    option_tables_fit_the_crossing(),
    "every registry row's option rows, option pages and page titles fit "
    "kMaxOptionRows, kMaxOptionPages and kOptionTitleChars: the OSD cell truncates, "
    "so a larger table would lose rows at run time"
);

consteval bool startup_settings_rows_declare_a_codec() {
    for (const CoreFactory& f : kCoreTable)
        if (f.profile.settings_in_startup_slot && !f.profile.config_codec)
            return false;
    return true;
}

static_assert(
    startup_settings_rows_declare_a_codec(),
    "settings_in_startup_slot writes the slot through the codec: the row must name one"
);

consteval std::size_t tasty_rows() {
    std::size_t n = 0;
    for (const CoreFactory& f : kCoreTable)
        n += f.profile.tasty_playable ? 1u : 0u;
    return n;
}

static_assert(tasty_rows() == 4, "exactly four registry rows are tasty_playable");

consteval bool tasty_names_join() {
    constexpr std::string_view kTastyNames[]{"MENU", "SNES", "MegaDrive", "PSX"};
    if (tasty_rows() != std::size(kTastyNames))
        return false;
    for (std::string_view want : kTastyNames) {
        std::size_t tagged = 0;
        for (const CoreFactory& f : kCoreTable)
            tagged += (f.profile.tasty_playable && f.profile.name == want) ? 1u : 0u;
        if (tagged != 1)
            return false;
    }
    return true;
}

static_assert(
    tasty_names_join(),
    "the tasty rows are MENU, SNES, MegaDrive and PSX by name: `tasty_plays` "
    "answers a CONF_STR name, so a tag on a renamed row is a core tasty cannot load"
);

constexpr bool takes_the_rowless_route(const CoreProfile& p) {
    return p.undeclared_role == kGenericProfile.undeclared_role
        && p.undeclared_start_mount == kGenericProfile.undeclared_start_mount;
}

consteval bool generic_rows_start_no_mount() {
    for (const CoreFactory& f : kCoreTable)
        if (f.make == &make_generic
            && !takes_the_rowless_route(f.profile)
            && f.profile.undeclared_start_mount != StartMount::Unmodelled)
            return false;
    return true;
}

static_assert(
    generic_rows_start_no_mount(),
    "a make_generic row arms an SC start mount only with the whole rowless route"
);

consteval bool generic_rows_keep_the_class_route() {
    for (const CoreFactory& f : kCoreTable)
        if (f.make == &make_generic
            && !takes_the_rowless_route(f.profile)
            && f.profile.undeclared_role != SlotRole::Image)
            return false;
    return true;
}

static_assert(
    generic_rows_keep_the_class_route(),
    "a make_generic row routes an undeclared slot to the slot service only with the "
    "whole rowless route"
);

consteval bool slot_formats_ride_the_slot_service() {
    for (const CoreFactory& f : kCoreTable) {
        for (const FileSlot& s : f.profile.slots) {
            if (s.disk_formats.empty())
                continue;
            if (s.role != SlotRole::Drive || is_load_row(s))
                return false;
            const svc::DiskFormatRow& last = s.disk_formats.back();
            if ((last.codec != svc::DiskCodec::Raw && !svc::admits_by_content(last.codec))
                || !last.ext.empty()
                || !last.magic.empty()
                || last.size_bytes != 0)
                return false;

            for (const svc::DiskFormatRow& row : s.disk_formats.first(s.disk_formats.size() - 1))
                if (row.ext.empty())
                    return false;
        }
    }
    return true;
}

static_assert(
    slot_formats_ride_the_slot_service(),
    "a FileSlot's disk_formats needs a Drive mount row, an extension on every row but "
    "the last, and a last catch-all row, Raw or a codec that admits by content"
);

consteval bool rowless_profile_keeps_its_defaults() {
    return kGenericProfile.kind == CoreKind::Generic
        && kGenericProfile.name.empty()
        && kGenericProfile.undeclared_role == SlotRole::Save
        && kGenericProfile.undeclared_start_mount == StartMount::Generic
        && kGenericProfile.start == StartRule::Chain;
}

static_assert(
    rowless_profile_keeps_its_defaults(),
    "kGenericProfile must stay Generic/nameless/Save/Generic/Chain: it is the answer "
    "every rowless core is built over"
);

consteval bool no_row_defaults_to_a_disc() {
    for (const CoreFactory& f : kCoreTable)
        if (f.profile.undeclared_role == SlotRole::Disc)
            return false;
    return true;
}

static_assert(no_row_defaults_to_a_disc(), "no row's undeclared_role may be Disc");

consteval bool servant_roles_have_a_machine_servant() {
    for (const CoreFactory& f : kCoreTable) {
        bool names_servant = f.profile.undeclared_role == SlotRole::Servant;
        for (const FileSlot& s : f.profile.slots)
            names_servant = names_servant || s.role == SlotRole::Servant;
        const MailboxServantRow& servant = f.mailbox_servant;
        if (names_servant && (!servant.declared() || servant.tie != ServantTie::Machine))
            return false;
    }
    return true;
}

static_assert(
    servant_roles_have_a_machine_servant(),
    "a slot of role Servant sits on a row whose own servant the machine attaches"
);

consteval bool caps_slots_route_alike_under_a_manifest() {
    for (const CoreFactory& f : kCoreTable) {
        for (const FileSlot& s : f.profile.slots) {
            if (is_load_row(s) || s.mount_index_form != MountIndexForm::ImageCaps)
                continue;
            if (slot_service_serves(role_of(f.profile, s.index))
                != slot_service_serves(role_of(mra::kArcadeProfile, s.index)))
                return false;
            if (start_mount_of(f.profile, s.index) != start_mount_of(mra::kArcadeProfile, s.index))
                return false;
        }
    }
    return true;
}

static_assert(
    caps_slots_route_alike_under_a_manifest(),
    "an ImageCaps slot takes the same route under its own row and under the manifest "
    "row: MAIN reads the index form off the name and the route off the build"
);

consteval bool block_fact_rows_are_generic(const CoreProfile& p) {
    return !p.host.front_end
        && p.services.empty()
        && p.slots.empty()
        && p.boot_assets.empty()
        && p.start_assets.empty()
        && p.signatures.empty()
        && p.windows.empty()
        && !p.staging.staged
        && !p.suppresses_mgl
        && !p.suppress_reset_status_write
        && !p.host.suppress_analog_followup
        && !p.host.analog_reshape
        && !p.host.stick_routing
        && p.host.cue_browse_dir.empty()
        && p.default_uart_baud == kDefaultUartBaud
        && p.disk_formats.empty()
        && p.option_rows.empty()
        && p.option_pages.empty()
        && p.init_additions.empty()
        && !p.blank_save.declared();
}

static_assert(
    block_fact_rows_are_generic(manifests::kPc110)
    && block_fact_rows_are_generic(manifests::kZ486)
    && block_fact_rows_are_generic(manifests::kZ386)
    && block_fact_rows_are_generic(manifests::kUneon)
);

consteval bool owns_its_block_service(const CoreProfile& p) {
    return p.block_service == BlockService::CoreOwn;
}

static_assert(
    owns_its_block_service(manifests::kAo486)
    && owns_its_block_service(manifests::kPc110)
    && owns_its_block_service(manifests::kZ486)
    && owns_its_block_service(manifests::kZ386)
    && owns_its_block_service(manifests::kPcxt)
    && owns_its_block_service(manifests::kTandy1000)
    && owns_its_block_service(manifests::kPcjr)
    && owns_its_block_service(manifests::kPcxtEga)
    && owns_its_block_service(manifests::kPcat286)
);

static_assert(
    manifests::kAo486.host.pause == PauseOnOsd::Option,
    "a row that declares no host policy must take the Option default"
);
static_assert(
    manifests::kUneon.block_service == BlockService::Generic
    && manifests::kUneon.block_drain_budget == 3
);

consteval bool starts_on_its_own_arm(const CoreProfile& p) {
    return p.start == StartRule::None;
}

static_assert(
    starts_on_its_own_arm(manifests::kAo486)
    && starts_on_its_own_arm(manifests::kPc110)
    && starts_on_its_own_arm(manifests::kZ486)
    && starts_on_its_own_arm(manifests::kZ386)
    && starts_on_its_own_arm(manifests::kPcxt)
    && starts_on_its_own_arm(manifests::kTandy1000)
    && starts_on_its_own_arm(manifests::kPcjr)
    && starts_on_its_own_arm(manifests::kPcxtEga)
    && starts_on_its_own_arm(manifests::kPcat286)
);
static_assert(manifests::kUneon.start == StartRule::Chain);
static_assert(manifests::kCdi.block_drain_budget == 1);
static_assert(manifests::kPsx.block_drain_budget == 1);
static_assert(manifests::kPcfx.block_drain_budget == 1);

static_assert(
    manifests::kPsx.block_sector_floor.is_sector(2352)
    && !manifests::kPsx.block_sector_floor.is_sector(1024)
);
static_assert(manifests::kCdi.block_sector_floor.is_sector(2568));
static_assert(
    manifests::kPcfx.block_sector_floor.is_sector(2448)
    && !manifests::kPcfx.block_sector_floor.is_sector(512)
);

consteval bool card_rows_are_well_formed() {
    for (const CoreFactory& f : kCoreTable) {
        const CoreProfile& p = f.profile;
        for (std::size_t i = 0; i < p.card_rows.size(); ++i) {
            const CardRow& row = p.card_rows[i];
            if (!row.whole())
                return false;
            if (p.reset.reacts(proto::ResetEdge::osd_toggle(row.bit, false)))
                return false;
            bool writable = false;
            for (const FileSlot& s : p.slots)
                writable = writable
                    || (s.index == row.slot
                        && !is_load_row(s)
                        && s.role == SlotRole::Save
                        && s.writable);
            if (!writable)
                return false;
            for (std::size_t j = i + 1; j < p.card_rows.size(); ++j)
                if (p.card_rows[j].bit == row.bit)
                    return false;
        }
    }
    return true;
}

static_assert(
    card_rows_are_well_formed(),
    "a card row names a writable Save slot, a New row its file whole and an Eject row "
    "none, each on a bit of its own that no reset reaction reads"
);

consteval bool host_bit_rows_are_well_formed() {
    for (const CoreFactory& f : kCoreTable) {
        const std::span<const HostBitRow> rows = f.profile.host_bits;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (!rows[i].bits.valid() || !rows[i].bits.fits_status())
                return false;
            for (std::size_t j = i + 1; j < rows.size(); ++j) {
                if (rows[i].fact == rows[j].fact)
                    return false;
                const proto::BitField& a = rows[i].bits;
                const proto::BitField& b = rows[j].bits;
                const std::optional<proto::StatusBit> a_last = a.end();
                const std::optional<proto::StatusBit> b_last = b.end();
                if (!a_last || !b_last)
                    return false;
                if (a.start <= *b_last && b.start <= *a_last)
                    return false;
            }
        }
    }
    return true;
}

static_assert(
    host_bit_rows_are_well_formed(),
    "a host_bits row is a valid field inside the status word, its fact declared once "
    "per profile, overlapping no other row"
);

consteval bool unless_rows_are_read() {
    const auto declares = [](const CoreProfile& p, HostFact fact) consteval {
        for (const HostBitRow& r : p.host_bits)
            if (r.fact == fact)
                return true;
        return false;
    };
    for (const CoreFactory& f : kCoreTable) {
        for (const BootAsset& r : f.profile.boot_assets)
            if (r.unless)
                return false;
        for (const BootAsset& r : f.profile.start_assets)
            if (r.unless && (f.has_ladder() || !declares(f.profile, *r.unless)))
                return false;
    }
    return true;
}

static_assert(
    unless_rows_are_read(),
    "a BootAsset::unless sits on a start_assets row of a ladderless profile, and names "
    "a HostFact that profile's host_bits declares"
);

consteval bool staging_cores_declare_blank_save() {
    for (const CoreFactory& f : kCoreTable) {
        if (!f.profile.staging.staged)
            continue;
        if (!f.profile.blank_save.declared() && !f.profile.blank_save.generic_ff)
            return false;
    }
    return true;
}

static_assert(
    staging_cores_declare_blank_save(),
    "a CoreProfile with a staging ladder mounts a deferred-create "
    "save slot, so it MUST declare blank_save: without it every "
    "read of a fresh save is answered 0xFF and the core reads its "
    "backup RAM as corrupt (pass BS / row item)"
);

consteval bool blank_fills_are_the_two_typed_bytes() {

    constexpr std::byte kZero{};
    for (const CoreFactory& f : kCoreTable) {
        const std::byte fill = f.profile.blank_save.fill;
        if (fill != kZero && fill != svc::BlankSaveSpec::kErased)
            return false;
    }
    return true;
}

static_assert(
    blank_fills_are_the_two_typed_bytes(),
    "a profile's blank_save.fill is std::byte{0x00} or BlankSaveSpec::kErased"
);

consteval bool save_labels_open_a_volume() {
    for (const CoreFactory& f : kCoreTable) {
        const svc::BlankSaveSpec& b = f.profile.blank_save;
        if (b.label.empty() != b.volume.empty())
            return false;
        if (!b.label.fits_in(b.header) || b.label > svc::kMaxSaveLabel)
            return false;
        if (b.volume > proto::kStagedSaveMaxBytes)
            return false;
    }
    return true;
}

static_assert(
    save_labels_open_a_volume(),
    "a blank_save label fits its header and the keeper's read buffer, and comes with the "
    "size of the volume it opens, one a stage can hold"
);

consteval std::size_t boot_buffers_of(std::span<const BootAsset> rows) {
    std::size_t outside = 0;
    bool group0 = false;
    for (const BootAsset& r : rows) {
        group0 = group0 || r.group == BootGroup::First;
        outside += r.group == BootGroup::First ? 0u : 1u;
    }
    return outside + (group0 ? 1u : 0u);
}

consteval BootAsset row_in(BootGroup group) {
    return BootAsset{.name = {}, .group = group};
}

constexpr BootAsset kTwoLayeredRows[] = {
    row_in(BootGroup::First),
    row_in(BootGroup::First),
    row_in(BootGroup::Second),
    row_in(BootGroup::Second)
};
static_assert(boot_buffers_of(kTwoLayeredRows) == 3);

consteval bool boot_buffers_fit_the_ceiling() {
    for (const CoreFactory& f : kCoreTable) {
        if (boot_buffers_of(f.profile.boot_assets) > kMaxBootBuffers)
            return false;
    }
    return true;
}

static_assert(
    boot_buffers_fit_the_ceiling(),
    "a manifest whose ladder can load more than kMaxBootBuffers boot assets "
    "outgrows app::InternedFile::kMaxLiveFiles; raise it only with its derivation"
);

consteval bool start_assets_fit_the_ceiling() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.profile.start_assets.size() > kMaxStartAssets)
            return false;
    }
    return true;
}

static_assert(
    start_assets_fit_the_ceiling(),
    "a manifest with more than kMaxStartAssets start assets outgrows "
    "app::InternedFile::kMaxLiveFiles; raise it only with its derivation"
);

constexpr bool declares_its_chain(const CoreProfile& p) {
    return p.start == StartRule::Chain && !p.start_assets.empty();
}

consteval bool start_rule_matches_its_rows() {
    for (const CoreFactory& f : kCoreTable)
        if (!declares_its_chain(f.profile)
            && (f.profile.start == StartRule::Assets) == f.profile.start_assets.empty())
            return false;
    return true;
}

static_assert(
    start_rule_matches_its_rows(),
    "StartRule::Assets is the rule of exactly the rows that declare start_assets, "
    "a Chain row's own chain aside"
);

consteval bool fixed_homes_are_the_cd_home() {
    for (const CoreFactory& f : kCoreTable) {
        for (const BootAsset& r : f.profile.start_assets)
            if (!r.subdir.empty())
                return false;
        for (const BootAsset& r : f.profile.boot_assets)
            if (!r.subdir.empty()
                && (r.anchor != AssetAnchor::CoreHome || r.subdir != f.profile.host.cue_browse_dir))
                return false;
    }
    return true;
}

static_assert(
    fixed_homes_are_the_cd_home(),
    "only a CD BIOS row names a fixed home, the one its CUE browser opens; every other "
    "file is in the session's home"
);

consteval bool chain_rows_are_well_formed() {
    const auto plain = [](std::span<const BootAsset> rows) consteval {
        for (const BootAsset& r : rows)
            if (r.sweep != AssetSweep::None || !r.dropped_by_exts.empty())
                return false;
        return true;
    };
    for (const CoreFactory& f : kCoreTable) {
        if (!plain(f.profile.boot_assets))
            return false;
        if (!declares_its_chain(f.profile)) {
            if (!plain(f.profile.start_assets))
                return false;
            continue;
        }
        if (f.has_ladder())
            return false;
        for (const BootAsset& r : f.profile.start_assets) {
            if (r.anchor != AssetAnchor::CoreHome || !r.subdir.empty())
                return false;

            if (r.sweep != AssetSweep::None && r.dest == WideIoIndex{})
                return false;
            if (!r.dropped_by_exts.empty() && r.dest != WideIoIndex{})
                return false;
        }
    }
    return true;
}

static_assert(
    chain_rows_are_well_formed(),
    "a Chain row's own rows anchor at the core home with no subdir; a sweep is never "
    "at index 0, a replaceable row always is, and no other row carries either fact"
);

consteval bool front_end_and_hint_rows_start_nothing() {
    for (const CoreFactory& f : kCoreTable)
        if ((f.profile.host.front_end || f.profile.name.empty())
            && f.profile.start != StartRule::None)
            return false;
    return true;
}

static_assert(
    front_end_and_hint_rows_start_nothing(),
    "the front end and a hint-only row run their own start arm: StartRule::None"
);

consteval bool front_end_is_the_menu_kind() {
    for (const CoreFactory& f : kCoreTable)
        if (f.profile.host.front_end != (f.profile.kind == CoreKind::Menu))
            return false;
    return !kGenericProfile.host.front_end;
}

static_assert(front_end_is_the_menu_kind(), "HostPolicy::front_end is set on the Menu row alone");

consteval bool start_ladder_rows_take_assets() {
    for (const CoreFactory& f : kCoreTable)
        if (f.profile.staging.save
            && !f.profile.staging.save->start_dir.empty()
            && f.profile.start != StartRule::Assets)
            return false;
    return true;
}

static_assert(
    start_ladder_rows_take_assets(),
    "a start ladder carries declared rows only: a start-dir save takes Assets"
);

consteval bool manifest_windows_fit_every_sourced_aperture() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.profile.windows.size() > kMaxCoreWindows)
            return false;
        std::array<hal::FabricRegion, kMaxCoreWindows> rows{};
        std::size_t n = 0;
        for (const CoreWindowDecl& w : f.profile.windows)
            rows[n++] = w.region;
        const bool fits = hal::every_sourced_aperture([&](const hal::FpgaAperture& ap) {
            return hal::fabric_rows_well_formed(std::span(rows).first(n), ap);
        });
        if (!fits)
            return false;
        std::size_t feeders = 0;
        for (const CoreWindowDecl& w : f.profile.windows) {
            if (w.region.name == nullptr || *w.region.name == '\0')
                return false;
            feeders += w.feeds_pcm ? 1u : 0u;
        }
        if (feeders > 1)
            return false;
    }
    for (std::size_t i = 0; i < kCoreTable.size(); ++i) {
        for (const CoreWindowDecl& a : kCoreTable[i].profile.windows) {
            for (std::size_t j = i + 1; j < kCoreTable.size(); ++j) {
                for (const CoreWindowDecl& b : kCoreTable[j].profile.windows) {
                    if (std::string_view(a.region.name) == std::string_view(b.region.name)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

static_assert(
    manifest_windows_fit_every_sourced_aperture(),
    "a declared core window must fit inside every sourced board aperture, carry "
    "a name, share that name with no other manifest's row, number at most "
    "kMaxCoreWindows per manifest and feed PCM from at most one row"
);

consteval bool pcm_rows_name_their_sources() {
    for (const CoreFactory& f : kCoreTable) {
        bool fed = false;
        for (const CoreWindowDecl& w : f.profile.windows)
            fed = fed || w.feeds_pcm;
        if (fed != f.feeds_pcm())
            return false;
    }
    return true;
}

static_assert(
    pcm_rows_name_their_sources(),
    "a row declares a feeds_pcm window exactly when it names a PCM source: the feeder "
    "builds each sheet's source through the row's own cell"
);

consteval bool share_rows_are_joined() {
    for (const CoreFactory& f : kCoreTable) {
        const bool declared = f.profile.share.has_value();
        if (declared != (f.make_share_host != nullptr))
            return false;
        if (!declared)
            continue;
        const ShareRow& row = *f.profile.share;
        if (row.bytes.empty() || row.default_dir.empty())
            return false;
        if (!row.page.holds(f.profile.windows, row.bytes))
            return false;
        if (row.poll <= infra::kNoWait)
            return false;
    }
    return true;
}

static_assert(
    share_rows_are_joined(),
    "a row declares a ShareRow exactly when it names a share host factory, and the "
    "row's page and its length lie inside the window its spot names"
);

consteval bool staging_rows_declare_a_ladder() {
    for (const CoreFactory& f : kCoreTable) {
        const bool staged = f.profile.staging.staged;
        const bool laddered = staged || ladder_rows(f.profile.slots) != 0;
        if (laddered != f.has_ladder())
            return false;
        const bool resets = f.profile.reset.ladders;
        if (resets && !laddered)
            return false;
        if (!staged && laddered && !resets)
            return false;
    }
    return true;
}

static_assert(
    staging_rows_declare_a_ladder(),
    "a CoreProfile with a staging order or a Ladder slot names the ladder that runs "
    "beside it, a profile with neither names none; a Ladder-slot row resets through it, "
    "and a staged row may"
);

consteval bool host_served_drives_own_the_block_service() {
    for (const CoreFactory& f : kCoreTable) {
        for (const DiskServantRow& d : f.disk_servants) {

            if (d.protocol == proto::DiskProtocol::Ide)
                continue;
            for (const proto::DiskProtocolRow& row : proto::kDiskProtocols) {
                if (row.protocol != d.protocol)
                    continue;
                for (const FileSlot& s : f.profile.slots) {
                    if (s.role != SlotRole::Ladder)
                        continue;
                    if (!row.units.contains(s.index.served_unit()))
                        continue;
                    if (f.profile.block_service != BlockService::CoreOwn)
                        return false;
                }
            }
        }
    }
    return true;
}

static_assert(
    host_served_drives_own_the_block_service(),
    "a Ladder slot at a disk-servant unit's index is a host-served drive, legal only "
    "on a BlockService::CoreOwn row: no generic drain may serve that index too"
);

consteval bool reinit_rows_ladder() {
    for (const CoreFactory& f : kCoreTable)
        if (f.profile.reset.reinits && (!f.profile.reset.ladders || !f.has_ladder()))
            return false;
    return true;
}

static_assert(reinit_rows_ladder(), "ResetRow::reinits implies ladders and a make_ladder column");

consteval bool laddered_rows_declare_one_disc_slot() {
    for (const CoreFactory& f : kCoreTable) {
        const std::size_t discs = disc_rows(f.profile.slots);
        const bool staged = f.profile.staging.staged;
        if (discs != (staged ? 1u : 0u))
            return false;
        if (discs == 1 && disc_slot_of(f.profile.slots) != f.profile.staging.disc_slot)
            return false;
    }
    return true;
}

static_assert(
    laddered_rows_declare_one_disc_slot(),
    "a staged row declares exactly one SlotRole::Disc slot and derives "
    "staging.disc_slot from it; any other row declares no Disc slot"
);

consteval bool staged_rows_grant_the_disc_crossing() {
    for (const CoreFactory& f : kCoreTable)
        if (f.profile.staging.staged && !f.profile.grants.has(Grant::Discs))
            return false;
    return true;
}

static_assert(
    staged_rows_grant_the_disc_crossing(),
    "a staged row's core reads HostServices::discs, so its profile must grant Discs"
);

consteval bool loader_rows_stream() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.has_loader() && !f.streams_files())
            return false;
    }
    return true;
}

static_assert(
    loader_rows_stream(),
    "a row with a MAIN loader answers the stream role: its profile cannot say no_stream_role"
);

consteval bool derived_rows_have_a_loader() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.derives_content && !f.has_loader())
            return false;
    }
    return true;
}

static_assert(derived_rows_have_a_loader(), "derives_content implies make_loader");

consteval bool loader_rows_keep_their_loader() {
    for (const CoreFactory& f : kCoreTable) {
        if (!f.has_loader())
            continue;
        const infra::OptRef<const CoreFactory> row{f};
        if (loader_for(row, hal::FabricAddr{}) != f.make_loader
            || loader_for(row, hal::FabricAddr{1}) != f.make_loader)
            return false;
    }
    return true;
}

static_assert(
    loader_rows_keep_their_loader(),
    "loader_for answers a row's own loader whatever the pick's address"
);

consteval bool companion_rows_declare_a_window() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.make_companion != nullptr && f.profile.windows.empty())
            return false;
    }
    return true;
}

static_assert(
    companion_rows_declare_a_window(),
    "a row with a MAIN companion declares the window its sibling file loads into"
);

consteval proto::FileSize largest_save_of_the_table() {
    proto::FileSize most{};
    for (const CoreFactory& f : kCoreTable)
        most = std::max(most, f.profile.largest_save);
    return most;
}

constexpr proto::FileSize kLargestDeclaredSave = largest_save_of_the_table();
static_assert(
    kLargestDeclaredSave == proto::FileSize{1'050'688},
    "the save lane holds an EasyFlash image whole, 64 + 128 x 8208 bytes "
    "(support/c64/c64.cpp ezfl_size): 2,112 bytes over the manifest saves' 1 MiB"
);

consteval bool sidecar_rows_are_alone() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.make_sidecar == nullptr)
            continue;
        if (f.make_companion != nullptr || !f.streams_files())
            return false;
    }
    return true;
}

static_assert(
    sidecar_rows_are_alone(),
    "a row with a MAIN sidecar builder has no companion and answers the stream role"
);

consteval bool serviced_rows_have_a_class_half() {
    for (const CoreFactory& f : kCoreTable)
        for (const FileSlot& s : f.profile.slots)
            if (s.via_slot_service
                && (s.role != SlotRole::Image || is_load_row(s) || f.make == &make_generic))
                return false;
    return true;
}

static_assert(
    serviced_rows_have_a_class_half(),
    "FileSlot::via_slot_service names an Image row of a core class that answers "
    "on_mount: a Save row is the slot service's already, and GenericCore refuses it"
);

consteval bool mounted_image_rows_are_announced() {
    for (const CoreFactory& f : kCoreTable) {
        for (const FileSlot& s : f.profile.slots) {
            const bool mounted = s.writable || !f.streams_files();
            if (s.role == SlotRole::Image && !is_load_row(s) && mounted && !s.via_slot_service)
                return false;
        }
    }
    return true;
}

static_assert(
    mounted_image_rows_are_announced(),
    "an Image row that is written, or whose core takes no stream, is a mount: it says "
    "via_slot_service, or the core is never told of the disk"
);

}

std::span<const CoreFactory> core_table() {
    return kCoreTable;
}

proto::FileSize largest_declared_save() noexcept {
    return kLargestDeclaredSave;
}

[[nodiscard]] infra::OptRef<const CoreFactory> find_core(std::string_view conf_str_name) {
    for (const CoreFactory& f : kCoreTable) {
        if (row_answers(f.profile, conf_str_name))
            return infra::OptRef<const CoreFactory>{f};
    }
    return {};
}

[[nodiscard]] infra::OptRef<const CoreFactory> find_core(
    std::string_view conf_str_name,
    LoadHint hint
) {
    if (hint == LoadHint::XmlManifest) {
        if (const auto own = find_core(conf_str_name); own && own->own_row_under_manifest)
            return own;
        for (const CoreFactory& f : kCoreTable) {
            if (f.manifest_doc)
                return infra::OptRef<const CoreFactory>{f};
        }
        return {};
    }
    return find_core(conf_str_name);
}

infra::OptRef<const IManifestDocRole> manifest_doc_role() {
    for (const CoreFactory& f : kCoreTable) {
        if (f.manifest_doc)
            return f.manifest_doc;
    }
    return {};
}

std::unique_ptr<IInputSink> make_input_sink(InputSinkId id) {
    switch (id) {
        case InputSinkId::KbdController:
            return std::make_unique<archie::KartController>();
        case InputSinkId::PacedKeycodes:
            return std::make_unique<minimig::AmigaKeyboard>();
        case InputSinkId::None:
        case InputSinkId::kCount:
            break;
    }
    return nullptr;
}

const CoreProfile& profile_for(std::string_view conf_str_name) {
    const auto row = find_core(conf_str_name);
    return row ? row->profile : kGenericProfile;
}

const CoreProfile& profile_for(std::string_view conf_str_name, LoadHint hint) {
    const auto row = find_core(conf_str_name, hint);
    return row ? row->profile : kGenericProfile;
}

}
