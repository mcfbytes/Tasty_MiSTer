// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_builder.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

#include "app/core_window_map.h"
#include "app/aperture_window_map.h"
#include "app/ocram_reply_reader.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "app/sector_route.h"
#include "cores/core_grant.h"
#include "cores/core_profile.h"
#include "cores/disk_servant_row.h"
#include "cores/generic_core.h"
#include "cores/generic_profile.h"
#include "cores/host_services.h"
#include "cores/registry.h"
#include "hal/fabric_region.h"
#include "hal/fpga_memory.h"
#include "hal/lw_sys_window.h"
#include "hal/osd_block.h"
#include "hal/pad_ident.h"
#include "hal/reg_word.h"
#include "hal/sector_block.h"
#include "hal/irq_pin.h"
#include "hal/sys_block.h"
#include "hal/sys_directory.h"
#include "hal/words_block.h"
#include "hal/words_types.h"
#include "infra/xthread/grant_lease.h"
#include "infra/prelude.h"
#include "os/map_length.h"
#include "proto/link/pad_block_decl.h"
#include "proto/disk_protocol_row.h"
#include "proto/link/lane_block_decl.h"
#include "proto/link/osd_block_decl.h"
#include "proto/link/sector_block_decl.h"
#include "proto/link/staging_extent.h"
#include "proto/link/sys_block_decl.h"
#include "proto/link/word_role_table.h"
#include "proto/link/words_block_decl.h"
#include "proto/word_role.h"
#include "infra/seat_owner_main.h"
#include "infra/seat_owner_rt.h"
#include "reactor/cause_set.h"

namespace mister::app {

namespace {

void say_no_ide_frames() noexcept {
    std::fprintf(
        stderr,
        "mister: the OCRAM lane is granted, but the core declares no IDE frames "
        "(C_CAPS bit 14): disk acts stay on the link\n"
    );
}

}

void CoreDeleter::operator()(cores::Core* p) const noexcept {
    delete p;
}

CoreBuilder CoreBuilder::on_board(Wiring wiring) noexcept {
    return CoreBuilder(wiring, infra::OptRef<hal::IDoorbellSource>{});
}

CoreBuilder CoreBuilder::over_source(Wiring wiring, hal::IDoorbellSource& src) noexcept {
    return CoreBuilder(wiring, infra::OptRef<hal::IDoorbellSource>{src});
}

infra::OptRef<xthread::WakeFlag> CoreBuilder::lamp_grant_(cores::GrantSet grants) const noexcept {
    return grants.has(cores::Grant::Lamp) ? terms_.disk_activity
                                          : infra::OptRef<xthread::WakeFlag>{};
}

hal::IDoorbellSource& CoreBuilder::source_() noexcept {
    if (seam_)
        return *seam_;
    uio_doorbells_.set_lw_window(terms_.lw_window);
    uio_doorbells_.set_line_space(terms_.doorbell_nodes);
    return uio_doorbells_;
}

CoreBuilder::CoreBuilder(Wiring wiring, infra::OptRef<hal::IDoorbellSource> seam) noexcept
    : bay_(wiring.bay),
      releases_(wiring.releases),
      terms_(wiring.terms),
      board_reach_(terms_),
      reach_(wiring.lw_reach ? *wiring.lw_reach : static_cast<ILwReach&>(board_reach_)),
      seam_(seam),
      evt_pump_(wiring.evts ? wiring.evts->pump : infra::OptRef<EvtPump>{}),
      lends_(
          wiring.sectors,
          wiring.sectors,
          wiring.evts,
          wiring.osds,
          wiring.osds,
          std::move(wiring.sys),
          std::move(wiring.pads),
          std::move(wiring.stages),
          std::move(wiring.disks)
      ),
      counts_cell_(wiring.counts_cell),
      enable_(counts_, counts_cell_, terms_.clock),
      ocram_(
          counts_,
          counts_cell_,
          terms_.clock,
          OcramHostEnable::Wiring{
              .window = wiring.ocram_window,
              .platform = wiring.ocram_platform,
              .mapped = wiring.ocram_mapped,
              .delay = wiring.ocram_delay,
              .reset = wiring.ocram_reset
          }
      ) {}

CoreBuilder::~CoreBuilder() {

    for (auto& lease : held_)
        (void)lease.release();
}

proto::LinkOp::AdoptCore CoreBuilder::build(const Ask& ask, Lane writer) {
    using Built = proto::LinkOp::Built;

    struct ClearReads {
        DirReads& reads;

        ~ClearReads() { reads = {}; }
    } const clear_reads{dir_reads_};

    lane_.reset();
    if (!claimed_)
        told_unserved_ = {};

    reap(writer);
    const bool claimed = std::exchange(claimed_, false);
    pad_arm_absent_ = false;

    struct UnbindUnlessKept {
        OcramHostEnable& ocram;
        bool keep = false;

        ~UnbindUnlessKept() {
            if (!keep)
                (void)ocram.unbind_disk_lane();
        }
    } disk_bind{ocram_};

    enable_.clear_masks();

    if (!claimed) {
        enable_.drop();
        enable_header_.reset();
    }

    if (ocram_.inherited_lane_run()) {
        drop_unbuilt_sector_();
        return {.outcome = Built::Refused, .err = Errc::inherited_run};
    }
    if (ask.name.empty()) {
        drop_unbuilt_sector_();
        return {.outcome = Built::NoName};
    }
    const cores::LoadHint hint = ask.manifest.path.empty() ? cores::LoadHint::None
                                                           : cores::LoadHint::XmlManifest;
    const auto row = cores::find_core(ask.name, hint);

    if (!terms_.vfs) {
        drop_unbuilt_sector_();
        return {.outcome = row ? Built::NoStorage : Built::RegistryMiss};
    }
    CoreBay::Lease lease = bay_.acquire();
    if (!lease) {
        drop_unbuilt_sector_();
        counts_.bay_full.add();
        publish_counts_(writer);
        return {.outcome = Built::Refused, .err = Errc::would_block};
    }
    BuiltCore& slot = *lease;

    const cores::CoreProfile& profile = cores::profile_for(ask.name, hint);
    const bool channel_saves = row && row->saves_by_channel();
    if (channel_saves) {
        slot.save_store = row->make_save_store(
            *terms_.vfs,
            terms_.disk_activity,
            terms_.mount_refusals,
            terms_.save_keeper
        );
    }

    if (channel_saves && slot.save_store == nullptr) {
        drop_unbuilt_sector_();
        return {.outcome = Built::Refused, .err = Errc::contract};
    }

    slot.frame_lane = grant_frame_lane_(profile.selects);
    grant_replies_(slot);

    cores::DiskPorts disk_ports{};
    if (row) {
        for (const cores::DiskServantRow& declared : row->disk_servants) {

            const proto::DiskProtocolRow& protocol = proto::disk_protocol_row(declared.protocol);
            const bool captures = protocol.captures();
            if (slot.frame_lane.granted()
                && !slot.frame_lane.ide_frames
                && protocol.lane
                && protocol.lane->needs_only(proto::LaneNeed::IdeFrames))
                say_no_ide_frames();
            const cores::ServantGrant serving{
                .vfs = *terms_.vfs,
                .activity = terms_.disk_activity,
                .clock = infra::OptRef<const os::IClock>{terms_.clock},
                .remount = terms_.remount,
                .replies = infra::opt_ref_of(captures ? slot.replies.get() : nullptr),
                .home = ask.home
            };
            std::unique_ptr<cores::IDiskServant>& servant = slot.disk_servants[declared.protocol];
            servant = declared.make(profile, serving);

            if (servant == nullptr) {
                drop_unbuilt_sector_();
                empty_slot_(slot);
                return {.outcome = Built::Refused, .err = Errc::contract};
            }
            disk_ports[declared.protocol] = terms_.disk[declared.protocol];
        }
    }

    slot.pcm_source = row ? row->pcm_source : cores::PcmSourceRow{};

    cores::SlotServantGrant lent{};
    if (row) {
        const cores::SlotServantTerms servant_terms{
            .vfs = *terms_.vfs,
            .remount = terms_.remount,
            .mount_reads = terms_.mount_reads
        };
        for (const cores::SlotServantRow& servant : row->slot_servants) {
            auto& held = slot.slot_servants[servant.slot];
            held = servant.make(servant_terms);
            lent.by_slot[servant.slot] = infra::opt_ref_of(held.get());
        }
    }

    if (!claimed && ask.fabric)
        grant_sector_(ask.irqs, ask.lw, profile, ask.fabric_gen, ask.lw_presence);

    const cores::GrantSet grants = profile.grants;
    const cores::HostServices services{
        .clock = terms_.clock,
        .bulk = terms_.bulk,
        .windows = adopt_windows(slot, grant_windows(profile)),
        .discs = grants.has(cores::Grant::Discs) ? infra::OptRef{terms_.discs}
                                                 : infra::OptRef<svc::disc::DiscReadService>{},
        .mailbox = grants.has(cores::Grant::Mailbox) ? infra::OptRef{terms_.mailbox}
                                                     : infra::OptRef<cores::IMailboxPort>{},
        .save_copy = grants.has(cores::Grant::SaveCopy)
            ? terms_.save_copy
            : infra::OptRef<const cores::SaveCopyCell>{},
        .disk = disk_ports,
        .disk_activity = lamp_grant_(grants),
        .save_store = infra::opt_ref_of(slot.save_store.get()),
        .slot_servants = lent,
        .name_row = infra::OptRef{cores::profile_for(ask.name)}
    };
    const cores::CoreGrant grant{*terms_.vfs, services, ask.manifest};
    slot.core = row ? row->make(profile, grant) : cores::make_generic(profile, grant);

    if (slot.core == nullptr) {
        drop_unbuilt_sector_();
        empty_slot_(slot);
        publish_counts_(writer);
        return {.outcome = Built::Refused, .err = Errc::contract};
    }
    const proto::CoreBaySlot at = xthread::index_as<proto::CoreBaySlot>(*bay_.index_of(&slot));

    const proto::BuildGeneration released = infra::at_index(levels_.released_gen, at);
    do {
        gen_ = gen_.next();
    } while (gen_ == released);
    slot.gen = gen_;
    counts_.builds.add();

    if (!sector().adopt_claim(LwLendKey{}, gen_))
        drop_unbuilt_sector_();

    grant_ocram_sector_(ask.irqs, profile, ask.fabric_gen, gen_, ask.conf_gen);
    grant_ocram_disk_(ask.irqs, ask.fabric_gen, gen_);
    if (slot.frame_lane.captures)
        grant_reply_ring_(ask.fabric_gen, gen_);
    grant_pad_(ask, profile, gen_);

    if (ocram_.has_osd()) {
        grant_ocram_osd_(ask.fabric_gen, gen_);
    } else {
        grant_osd_(ask.lw, profile, ask.fabric_gen, gen_, ask.lw_presence);
    }
    grant_sys_(ask.irqs, ask.lw, ask.fabric_gen, gen_, ask.lw_presence);
    grant_words_(ask.lw, ask.fabric_gen, gen_, ask.lw_presence);
    grant_stage_(ask.fabric_gen, gen_);
    carve_disks_(slot);

    grant_ocram_lane_(ask.irqs, profile.selects, writer);
    lane_ = find_lane_(ask.lw, ask.lw_presence);

    slot.routes.osd = ocram_osd().built_as(gen_)
        ? Carrier::Ocram
        : (osd().built_as(gen_) ? Carrier::Lw : Carrier::Spi);

    slot.routes.pads = pad().built_as(gen_) ? Carrier::Lw : Carrier::Spi;

    slot.routes.off_link_slots = sector().built_as(gen_) ? sector().held()->bridge_slots()
                                                         : proto::BlockSlotMask{};

    if (ocram_sector().built_as(gen_))
        slot.routes.off_link_slots = ocram_sector().held()->bridge_slots();

    const bool events = ocram_sector().built_as(gen_) && ocram_sector().held()->events;
    slot.routes.events = events ? Carrier::Ocram : Carrier::Spi;
    slot.routes.status = sys().built_as(gen_) ? Carrier::Lw
                                              : (events ? Carrier::Ocram : Carrier::Spi);

    slot.routes.downloads = writer && writer->granted() ? Carrier::Ocram : Carrier::Spi;

    slot.routes.frames = slot.frame_lane.granted() ? Carrier::Ocram : Carrier::Spi;

    slot.routes.declared_slots = ask.mount_slots.united(profile_slot_mask(profile));

    slot.routes.lane_blocks = ocram_disk().built_as(gen_);

    const auto refuse_built = [&](Errc why) -> proto::LinkOp::AdoptCore {
        drop_ocram_lane_(writer);
        (void)ocram_disk().retire();
        (void)evt().retire();
        lane_.reset();
        held_[at] = std::move(lease);
        free_(at, writer);
        return {.outcome = Built::Refused, .err = why};
    };

    if (!slot.routes.lane_blocks && !ocram_.unbind_disk_lane())
        return refuse_built(Errc::bridge_state);
    if (const std::optional<Errc> why = missing_part_(slot.routes)) {
        const std::string_view named = infra::errc_name(*why).value_or("?");
        std::fprintf(
            stderr,
            "mister: the core left out a link part that nothing else carries (%.*s): "
            "refused\n",
            static_cast<int>(named.size()),
            named.data()
        );
        return refuse_built(*why);
    }
    if (slot.routes.block_poll() != proto::link::BlockPollRoute::Spi)
        ++counts_.poll_retirements;
    derive_enable_served_();
    publish_counts_(writer);
    disk_bind.keep = slot.routes.lane_blocks;
    held_[at] = std::move(lease);
    return {.slot = at, .outcome = Built::Core, .gen = gen_};
}

void CoreBuilder::forget(const proto::LinkOp::AdoptCore& op, Lane writer) noexcept {
    const proto::CoreBaySlot at = op.slot;
    if (op.outcome != proto::LinkOp::Built::Core || !in_bay(at))
        return;
    if (!held_[at] || held_[at]->gen != op.gen)
        return;

    if (held_[at]->routes.block_poll() != proto::link::BlockPollRoute::Spi)
        --counts_.poll_retirements;

    if (ocram_disk().built_as(op.gen)) {
        (void)ocram_.unbind_disk_lane();
        (void)ocram_disk().retire();
        (void)evt().retire();
    }
    free_(at, writer);
}

void CoreBuilder::reap(Lane writer) noexcept {
    BayReleases levels{};
    if (!released_.take_if_changed(releases_, levels))
        return;
    levels_ = levels;
    for (const proto::CoreBaySlot s : kAllBaySlots) {
        if (held_[s] && held_[s]->gen == infra::at_index(levels.released_gen, s))
            free_(s, writer);
    }
}

std::optional<AllLeasesHome> CoreBuilder::leases_home(
    const ParkReceipt& receipt,
    Lane writer
) noexcept {

    if (lends_.any_mapped())
        return std::nullopt;
    release_stage_();

    for (CoreBay::Lease& l : held_)
        if (l)
            home_disks_(*l);
    if (words_ && words_->carved())
        return std::nullopt;
    drop_windows(receipt, writer);
    return AllLeasesHome{};
}

std::optional<AllLeasesHome> CoreBuilder::nothing_lent() const noexcept {
    if (lends_.any_mapped() || counts_.builds != infra::Tally{})
        return std::nullopt;
    return AllLeasesHome{};
}

void CoreBuilder::drop_windows(const ParkReceipt&, Lane writer) noexcept {

    enable_.drop();
    ocram_.drop();
    enable_header_.reset();
    for (CoreBay::Lease& l : held_) {
        if (!l)
            continue;
        for (auto& w : l->windows)
            w.reset();
        l->fed_ring.reset();
    }
    dir_reads_ = {};
    lane_.reset();
    stage_.reset();
    words_.reset();
    drop_ocram_lane_(writer);
}

Ex<CoreBuilder::Directory> CoreBuilder::directory_(
    const proto::AxiLwDecl& decl,
    hal::LwPresence lw_presence
) noexcept {
    DirReads::Entry* free_slot = nullptr;
    for (DirReads::Entry& e : dir_reads_.rows) {
        if (e.read && e.decl == decl)
            return *e.read;
        if (!e.read && !free_slot)
            free_slot = &e;
    }
    auto got = read_directory(reach_, decl, lw_presence);
    if (got) {
        directory_reads_.add();
    } else if (!lw_presence.lets_discover()) {

        if (lw_presence.firewall_held()) {
            counts_.lw_firewall_held_refusals.add();
        } else {
            counts_.lw_undiscovered_refusals.add();
        }
    }
    if (free_slot)
        *free_slot = DirReads::Entry{.decl = decl, .read = got};
    return got;
}

std::optional<CoreBuilder::DirHit> CoreBuilder::next_directory_(
    std::span<const proto::AxiLwDecl> rest,
    hal::LwPresence lw_presence
) noexcept {
    while (!rest.empty()) {
        const proto::AxiLwDecl decl = rest.front();
        rest = rest.subspan(1);
        if (!may_carry_pads(decl))
            continue;
        auto dir = directory_(decl, lw_presence);
        if (!dir)
            continue;
        return DirHit{.dir = *dir, .decl = decl, .rest = rest};
    }
    return std::nullopt;
}

namespace {

[[nodiscard]] constexpr const char* tier_name(proto::DirEntryKind kind) noexcept {
    switch (kind) {
        case proto::DirEntryKind::Pad:
            return "PAD";
        case proto::DirEntryKind::Sector:
            return "SECTOR";
        case proto::DirEntryKind::Osd:
            return "OSD";
        case proto::DirEntryKind::Sys:
            return "SYS";
        case proto::DirEntryKind::Lane:
            return "LANE";
        case proto::DirEntryKind::Words:
            return "WORDS";
    }
    return "?";
}

[[nodiscard]] constexpr const char* codes_name(proto::link::KeyStoreCodes codes) noexcept {
    switch (codes) {
        case proto::link::KeyStoreCodes::Ps2:
            return "PS/2";
        case proto::link::KeyStoreCodes::NativeKeycode:
            return "Amiga keycode";
        case proto::link::KeyStoreCodes::Unrecognised:
            return "unrecognised";
    }
    return "?";
}

void say_pad_granted(const LwPad& pad) noexcept {
    const char* const want = codes_name(pad.images->codes());
    if (pad.keys()) {
        std::fprintf(
            stderr,
            "mister: the LW PAD block is granted: pads, keyboard and mouse (%s code set)\n",
            want
        );
        return;
    }
    if (!pad.block.keys()) {
        std::fprintf(
            stderr,
            "mister: the LW PAD block is granted: pads only; its entry lists no "
            "key and mouse stores (K0 0x04, 0x05), so keys and mouse stay on "
            "the link\n"
        );
        return;
    }
    std::fprintf(
        stderr,
        "mister: the LW PAD block is granted: pads only; its entry declares the %s code "
        "set (K9 bits 2:1) and this core's frames are %s, so keys and mouse stay on the "
        "link\n",
        codes_name(pad.block.key_codes),
        want
    );
}

void say_pad_refused(std::optional<Error> refusal) noexcept {
    if (refusal && refusal->code == Errc::not_found) {
        std::fprintf(
            stderr,
            "mister: the LW PAD block is not granted: this core's LW directory "
            "lists no PAD entry this host decodes; pads, keys and mouse stay on "
            "the link\n"
        );
        return;
    }
    const Error e = refusal.value_or(Error{Errc::contract, ERR_SITE(), 0});
    std::fprintf(
        stderr,
        "mister: the LW PAD block is not granted (%s, detail 0x%08x): pads, keys and "
        "mouse stay on the link\n",
        infra::errc_name(e.code).value_or("?").data(),
        e.detail
    );
}

void say_words_refused(bool read_one, std::optional<Error> refusal) noexcept {
    if (!read_one) {
        std::fprintf(
            stderr,
            "mister: the LW WORDS block is not granted: no LW directory could be "
            "read, so disk status and STAGE stay on the link\n"
        );
        return;
    }
    if (refusal && refusal->code == Errc::not_found) {
        std::fprintf(
            stderr,
            "mister: this core's LW directory lists no WORDS entry (kind 6, "
            "major 2): disk status and STAGE stay on the link\n"
        );
        return;
    }
    const Error e = refusal.value_or(Error{Errc::contract, ERR_SITE(), 0});
    std::fprintf(
        stderr,
        "mister: the LW WORDS block is refused (%s, detail 0x%08x): disk status and STAGE "
        "stay on the link\n",
        infra::errc_name(e.code).value_or("?").data(),
        e.detail
    );
}

}

bool CoreBuilder::served_(proto::DirEntryKind kind) noexcept {
    if (reach_.serves(kind))
        return true;
    if (std::ranges::find(told_unserved_, kind) != told_unserved_.end())
        return false;
    const auto slot = std::ranges::find(told_unserved_, std::optional<proto::DirEntryKind>{});
    if (slot != told_unserved_.end())
        *slot = kind;
    std::fprintf(
        stderr,
        "mister: the LW %s block is not granted on this board: its LW reach does not "
        "serve that kind, so this tier stays where it was\n",
        tier_name(kind)
    );
    return false;
}

std::optional<proto::link::LaneBlockDecl> CoreBuilder::find_lane_(
    std::span<const proto::AxiLwDecl> lw,
    hal::LwPresence lw_presence
) noexcept {
    if (!std::ranges::any_of(lw, may_carry_pads))
        return std::nullopt;
    if (!served_(proto::DirEntryKind::Lane))
        return std::nullopt;
    for (auto hit = next_directory_(lw, lw_presence); hit;
         hit = next_directory_(hit->rest, lw_presence)) {
        if (auto lane = proto::link::find_lane_block(hit->dir.image, hit->decl.size))
            return *lane;
    }
    return std::nullopt;
}

void CoreBuilder::attach_enable_header_(const Directory& dir) noexcept {
    if (enable_.attached())
        return;

    if (terms_.lw_header) {
        enable_.attach(*terms_.lw_header);
        return;
    }
    auto header = dir.win.map<hal::SysDirectory>(hal::LwOffset{});
    if (!header)
        return enable_.attach_unmapped();
    enable_header_.emplace(std::move(*header));
    enable_.attach(enable_header_->lend());
}

void CoreBuilder::derive_enable_served_() noexcept {
    enable_.clear_masks();
    if (!enable_.attached())
        return;

    if (sector().built_as(gen_)) {
        enable_.note_grant(proto::DirEntryKind::Sector, sector().held()->block.index, true);
    }
    if (osd().built_as(gen_)) {
        enable_.note_grant(
            proto::DirEntryKind::Osd,
            osd().held()->block.index,
            osd().held()->block.line.declared()
        );
    }
    if (sys().built_as(gen_)) {
        enable_.note_grant(proto::DirEntryKind::Sys, sys().held()->block.index, true);
    }
    if (pad().built_as(gen_)) {
        enable_.note_grant(
            proto::DirEntryKind::Pad,
            pad().held()->block.index,
            pad().held()->block.line.declared()
        );
    }
    if (words_ && words_->stamp().names(gen_)) {
        enable_.note_grant(proto::DirEntryKind::Words, words_->block().index, false);
    }
}

void CoreBuilder::grant_stage_(FabricGeneration fabric_gen, proto::BuildGeneration gen) noexcept {
    if (!stage().wired())
        return;

    if (!stage().retire())
        return;

    const infra::OptRef<StageWords> words = stage_words();
    if (!words)
        return;
    auto got = grant_stage(*words);
    if (!got) {
        std::fprintf(
            stderr,
            "mister: the core's STAGE extent is refused (%s, detail 0x%08x): ROM images "
            "stay on the link\n",
            infra::errc_name(got.error().code).value_or("?").data(),
            got.error().detail
        );
        return;
    }
    std::fprintf(
        stderr,
        "mister: the core's STAGE extent is granted: core 0x%s, 0x%s bytes; ROM images "
        "go by DDR while the CPU is halted\n",
        got->extent.base.padded_hex().c_str(),
        got->extent.size.hex().c_str()
    );
    stage().install(LwLendKey{}, std::move(*got), LwGrantStamp::built_as(gen, fabric_gen));
}

Ex<LwStage> CoreBuilder::grant_stage(const StageWords& words) noexcept {
    const std::optional<hal::RegWord> base = words.base.read();
    const std::optional<hal::RegWord> size = words.size.read();
    if (!base || !size)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    auto extent = proto::link::StagingExtent::read({.base = *base, .size = *size});
    if (!extent)
        return std::unexpected(extent.error());
    return LwStage{.doorbell = words.doorbell.lend(), .done = words.done.lend(), .extent = *extent};
}

void CoreBuilder::grant_pad_(
    const Ask& ask,
    const cores::CoreProfile& profile,
    proto::BuildGeneration gen
) noexcept {
    if (!pad().wired())
        return;
    if (!std::ranges::any_of(ask.lw, may_carry_pads))
        return;

    if (!pad().retire()) {
        counts_.pad_refusals.add();
        std::fprintf(
            stderr,
            "mister: the LW PAD block is not granted: the last build's PAD lease "
            "is still out, so pads, keys and mouse stay on the link\n"
        );
        return;
    }
    bool arm_absent = false;
    std::optional<Error> refusal{};
    for (auto hit = next_directory_(ask.lw, ask.lw_presence); hit;
         hit = next_directory_(hit->rest, ask.lw_presence)) {
        auto got = grant_pads(hit->dir, hit->decl);
        if (!got) {
            if (got.error().code != Errc::not_found || !refusal)
                refusal = got.error();
            arm_absent = arm_absent
                || proto::link::pad_link_arm_absent(hit->dir.image, hit->decl.size);
            continue;
        }

        got->wire.analog_capable = ask.terms.analog_capable;
        got->wire.suppress_analog_followup = profile.host.suppress_analog_followup;
        got->wire.translation = ask.translation;
        if (profile.pad_images)
            got->images = &*profile.pad_images;
        say_pad_granted(*got);
        pad().install(LwLendKey{}, std::move(*got), LwGrantStamp::built_as(gen, ask.fabric_gen));
        counts_.pad_grants.add();
        attach_enable_header_(hit->dir);
        return;
    }
    counts_.pad_refusals.add();

    if (arm_absent) {
        pad_arm_absent_ = true;
        counts_.pad_no_arm.add();
        std::fprintf(
            stderr,
            "mister: LW PAD grant refused on a core built without the link's pad arm "
            "(PAD K9 bit 0): the core is refused\n"
        );
        return;
    }
    if (refusal)
        say_pad_refused(refusal);
}

Ex<CoreBuilder::Directory> CoreBuilder::read_directory(
    ILwReach& reach,
    const proto::AxiLwDecl& decl,
    hal::LwPresence lw
) noexcept {
    if (!lw.lets_discover())
        return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
    if (!may_carry_pads(decl)) {
        return std::unexpected(decl.offset.refusal(Errc::aperture_range, ERR_SITE()));
    }
    auto win = reach.discover(decl);
    if (!win)
        return std::unexpected(win.error());
    auto dir = win->map<hal::SysDirectory>(hal::LwOffset{});
    if (!dir)
        return std::unexpected(dir.error());
    const proto::link::SysDirectoryImage image = proto::link::SysDirectoryImage::read(*dir);

    if (auto ok = image.valid_for(decl); !ok)
        return std::unexpected(ok.error());
    return Directory{*win, image};
}

Ex<LwPad> CoreBuilder::grant_pads(const Directory& dir, const proto::AxiLwDecl& decl) noexcept {
    auto block = proto::link::find_pad_block(dir.image, decl.size);
    if (!block)
        return std::unexpected(block.error());

    auto ident = dir.win.map<hal::PadIdent>(block->offset);
    if (!ident)
        return std::unexpected(ident.error());
    const hal::RegWord id = ident->read(hal::PadIdent::Reg::Id);
    if (id != hal::RegWord{hal::PadIdent::kId}) {
        return std::unexpected(id.refusal(Errc::bad_format, ERR_SITE()));
    }
    auto regs = dir.win.map<hal::UioRegFile>(block->offset);
    if (!regs)
        return std::unexpected(regs.error());
    return LwPad{.regs = std::move(*regs), .block = *block};
}

bool CoreBuilder::fabric_owned(
    const proto::IrqBinding& b,
    std::span<const proto::AxiLwDecl> lw
) noexcept {
    if (b.klass != proto::IrqClass::Blk || b.cause_base == hal::LwOffset{})
        return false;
    return std::ranges::any_of(lw, [&b](const proto::AxiLwDecl& d) noexcept {
        return may_carry_pads(d) && d.holds(b.cause_base);
    });
}

std::optional<hal::LwOffset> CoreBuilder::claim_sector(const Claim& c, Lane writer) noexcept {
    dir_reads_ = {};
    told_unserved_ = {};

    enable_.drop();
    enable_header_.reset();
    const cores::CoreProfile& profile = cores::profile_for(
        c.name,
        c.manifest ? cores::LoadHint::XmlManifest : cores::LoadHint::None
    );
    drop_unbuilt_sector_();
    grant_sector_(c.irqs, c.lw, profile, c.fabric_gen, c.lw_presence);
    claimed_ = true;
    publish_counts_(writer);
    return unbuilt_cause_();
}

std::optional<hal::LwOffset> CoreBuilder::unbuilt_cause_() const noexcept {
    if (!sector().unbuilt() || sector().abandoned())
        return std::nullopt;

    return sector().held()->block.line.cause;
}

void CoreBuilder::drop_unbuilt_sector_() noexcept {
    if (sector().unbuilt())
        (void)sector().retire();
}

void CoreBuilder::grant_sector_(
    std::span<const proto::IrqBinding> irqs,
    std::span<const proto::AxiLwDecl> lw,
    const cores::CoreProfile& profile,
    FabricGeneration fabric_gen,
    hal::LwPresence lw_presence
) noexcept {
    const infra::OptRef<const svc::disc::ISectorProgram> program = profile.sector_program;
    if (!program || !sector().wired())
        return;

    if (ocram_.disk_lane_bound()) {
        (void)sector().retire();
        return;
    }

    if (sector_on_mailbox_(profile)) {
        (void)sector().retire();
        return;
    }
    if (!std::ranges::any_of(lw, may_carry_pads))
        return;
    if (!served_(proto::DirEntryKind::Sector)) {
        counts_.sector_refusals.add();
        return;
    }

    if (!sector().retire()) {
        counts_.sector_refusals.add();
        return;
    }
    for (auto hit = next_directory_(lw, lw_presence); hit;
         hit = next_directory_(hit->rest, lw_presence)) {
        auto got = grant_sector(hit->dir, hit->decl, *program, source_(), terms_.doorbells, irqs);
        if (!got)
            continue;
        got->cards = grant_cards_(got->block, profile);
        sector().install(LwLendKey{}, std::move(*got), LwGrantStamp::claimed_on(fabric_gen));
        counts_.sector_grants.add();
        attach_enable_header_(hit->dir);
        return;
    }
    counts_.sector_refusals.add();
}

bool CoreBuilder::card_admitted(
    const cores::CoreProfile& profile,
    const proto::link::SectorBlockDecl::Card& card,
    proto::SlotIndex block_slot
) noexcept {

    const bool save_slot = std::ranges::any_of(profile.slots, [&](const auto& s) noexcept {
        return s.index.block_slot() == card.slot && s.writable && s.role == cores::SlotRole::Save;
    });
    return save_slot
        && card.reads
        && card.writes
        && card.frame_admitted()
        && card.slot != block_slot;
}

std::array<LwSector::Card, proto::link::SectorBlockDecl::kCards> CoreBuilder::grant_cards_(
    const proto::link::SectorBlockDecl& block,
    const cores::CoreProfile& profile
) noexcept {
    std::array<LwSector::Card, proto::link::SectorBlockDecl::kCards> cards{};
    for (std::size_t c = 0; c < cards.size(); ++c) {
        const proto::link::SectorBlockDecl::Card& card = block.cards[c];
        if (!card.declared())
            continue;

        const bool slot_taken = std::ranges::any_of(
            cards,
            [&card](const LwSector::Card& g) noexcept {
                return g.decl.declared() && g.decl.slot == card.slot;
            }
        );
        if (slot_taken || !card_admitted(profile, card, block.slot)) {
            counts_.card_refusals.add();
            continue;
        }
        auto image = card_region_(card);
        if (!image) {
            counts_.card_refusals.add();
            continue;
        }
        cards[c] = LwSector::Card{.decl = card, .image = *image};
        counts_.card_grants.add();
    }
    return cards;
}

Ex<hal::ApertureRegion> CoreBuilder::card_region_(
    const proto::link::SectorBlockDecl::Card& card
) const noexcept {
    return terms_.aperture.physical_of(card.wsrc).and_then([&](os::PhysAddr at) {
        return terms_.aperture.resolve(at, card.extent.bytes(), "lw-card-image");
    });
}

Ex<LwSector> CoreBuilder::grant_sector(
    const Directory& dir,
    const proto::AxiLwDecl& decl,
    const svc::disc::ISectorProgram& program,
    hal::IDoorbellSource& src,
    const hal::DoorbellPolicy& policy,
    std::span<const proto::IrqBinding> taken
) noexcept {
    auto found = proto::link::find_sector_block(dir.image, decl);
    if (!found)
        return std::unexpected(found.error());
    const proto::link::SectorBlockDecl& block = *found;

    if (block.slot != program.slot() || block.frame_bytes() != program.frame_bytes()) {
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), block.frame_words});
    }

    const hal::LwOffset at = decl.offset.plus(block.offset);
    if (block.line.cause != at) {
        return std::unexpected(block.line.cause.refusal(Errc::dt_missing, ERR_SITE()));
    }
    if (!policy.line_in_pool(block.line.line)) {
        return std::unexpected(
            Error{Errc::slot_range, ERR_SITE(), os::to_ordinal(block.line.line)}
        );
    }

    if (std::ranges::any_of(taken, [&](const proto::IrqBinding& b) {
            return b.line == block.line.line
                && !(b.cause_base == at
                     && fabric_owned(b, std::span<const proto::AxiLwDecl>(&decl, 1)));
        })) {
        return std::unexpected(Error{Errc::busy, ERR_SITE(), os::to_ordinal(block.line.line)});
    }
    auto regs = dir.win.map<hal::SectorBlock>(block.offset);
    if (!regs)
        return std::unexpected(regs.error());

    const hal::RegWord id = regs->read(hal::SectorBlock::Reg::Id);
    if (id != hal::RegWord{hal::SectorBlock::kId}) {
        return std::unexpected(id.refusal(Errc::bad_format, ERR_SITE()));
    }
    auto line = src.open_line(block.line.line);
    if (!line)
        return std::unexpected(line.error());
    return LwSector{
        .regs = std::move(*regs),
        .line = std::move(*line),
        .block = block,
        .program = infra::OptRef<const svc::disc::ISectorProgram>{program}
    };
}

bool CoreBuilder::bridge_refused(Lane writer) noexcept {
    bool refused = false;

    if (const auto a = sector().answered()) {

        const auto held = sector().held();
        refused = !a->bound
            || !held.has_value()
            || !held->card_slots().minus(a->cards_on_lw).empty();
    }

    if (const auto a = sys().answered())
        refused = refused || !a->bound;

    if (const auto a = ocram_sector().answered()) {
        const auto held = ocram_sector().held();
        refused = refused
            || !a->on_ocram
            || !held.has_value()
            || !held->mount_slot_mask().minus(a->cards_on_lw).empty()
            || (held->events && !a->notices);
    }
    refused = disk_lane_refused_() || refused;

    if ((ocram_osd().built_as(gen_)
         || ocram_sector().built_as(gen_)
         || ocram_disk().built_as(gen_)
         || (writer && writer->granted())
         || captures_built_())
        && ocram_.session_lost())
        refused = true;
    if (!refused)
        return false;
    counts_.bridge_refusals.add();
    publish_counts_(writer);
    return true;
}

bool CoreBuilder::disk_lane_refused_() noexcept {
    if (const auto a = ocram_disk().answered(); a && !a->bound)
        return true;
    if (!ocram_disk().built_as(gen_))
        return false;
    const auto lane = ocram_disk().route();
    if (!lane || lane->gone != gen_)
        return false;
    std::fprintf(stderr, "mister: OCRAM: the disk lane's transfer never ended: session lost\n");
    return true;
}

proto::BlockSlotMask CoreBuilder::profile_slot_mask(const cores::CoreProfile& profile) noexcept {
    proto::BlockSlotMask mask{};
    for (const cores::FileSlot& s : profile.slots)
        mask = mask.with_or_all(s.index.block_slot());
    return mask;
}

bool CoreBuilder::fabric_route(std::string_view name, bool manifest) noexcept {
    const cores::LoadHint hint = manifest ? cores::LoadHint::XmlManifest : cores::LoadHint::None;
    return cores::profile_for(name, hint).sector_program.has_value();
}

void CoreBuilder::grant_ocram_osd_(
    FabricGeneration fabric_gen,
    proto::BuildGeneration gen
) noexcept {
    if (!ocram_osd().wired())
        return;
    if (!ocram_osd().retire()) {
        counts_.osd_refusals.add();
        return;
    }
    const std::optional<hal::ocram::RingLend> ring = ocram_.lend_osd();
    const std::optional<proto::OsdRowCount> rows = ocram_.osd_rows();
    if (!ring || !rows) {
        counts_.osd_refusals.add();
        return;
    }
    ocram_osd().install(
        LwLendKey{},
        OcramOsd{.ring = *ring, .rows = *rows},
        LwGrantStamp::built_as(gen, fabric_gen)
    );
    counts_.osd_grants.add();
    ocram_.bind_osd();
    std::fprintf(
        stderr,
        "mister: OCRAM: OSD ring granted, %s image rows from the hello\n",
        rows->text().c_str()
    );
}

void CoreBuilder::grant_ocram_disk_(
    std::span<const proto::IrqBinding> irqs,
    FabricGeneration fabric_gen,
    proto::BuildGeneration gen
) noexcept {
    if (!ocram_disk().wired() || !evt().wired())
        return;
    const auto none = [](const char* why) {
        std::fprintf(stderr, "mister: OCRAM: no disk lane: %s\n", why);
    };

    if (!ocram_disk().retire())
        return none("the last build's lease is still out");
    const std::optional<OcramHostEnable::DiskLends> lends = ocram_.lend_disk_lane();
    if (!lends)
        return;
    const std::optional<os::UioLine> line = lends->evt.desc().line();
    if (!line || !terms_.doorbells.line_in_pool(*line))
        return none("its EVT line is not in the board's pool");
    if (std::ranges::any_of(irqs, [&line](const proto::IrqBinding& b) { return b.line == *line; }))
        return none("an IRQ row claims its EVT line");
    if (!evt().retire())
        return none("the last build's EVT lease is still out");
    auto opened = source_().open_line(*line);
    if (!opened)
        return none("its EVT line does not open");
    evt().install(
        LwLendKey{},
        OcramEvt{.ring = lends->evt, .line = std::move(*opened)},
        LwGrantStamp::built_as(gen, fabric_gen)
    );
    ocram_disk().install(
        LwLendKey{},
        OcramDisk{.ring = lends->ring},
        LwGrantStamp::built_as(gen, fabric_gen)
    );
    std::fprintf(stderr, "mister: OCRAM: disk lane granted\n");
}

std::optional<Errc> CoreBuilder::missing_part_(const SessionRoutes& routes) const noexcept {
    const hal::ocram::OcramCaps caps = ocram_.link_caps();
    if (caps.spi_blk_removed()
        && !routes.declared_slots.empty()
        && routes.block_poll() == proto::link::BlockPollRoute::Spi)
        return Errc::link_blocks_removed;
    if (caps.spi_osd_removed() && routes.osd == Carrier::Spi)
        return Errc::link_osd_removed;

    if (caps.spi_evt_removed() && routes.events == Carrier::Spi)
        return Errc::link_events_removed;
    if (pad_arm_absent_ && routes.pads == Carrier::Spi)
        return Errc::link_pads_removed;
    return std::nullopt;
}

void CoreBuilder::grant_ocram_lane_(
    std::span<const proto::IrqBinding> irqs,
    const proto::SelectUses& selects,
    Lane writer
) noexcept {
    drop_ocram_lane_(writer);
    if (!writer)
        return;

    if (!selects.lane_may_play(proto::LinkSel::Fpga))
        return;
    const std::optional<hal::ocram::LaneShape> served = ocram_.lane_shape();
    if (!served || !served->serves(hal::ocram::LaneArg::Sel::Fpga))
        return;
    const std::optional<hal::ocram::RingDesc> ring = ocram_.lane_ring();
    const std::optional<hal::ocram::RingLend> lend = ocram_.lend_lane();
    if (!ring || !lend)
        return;
    std::optional<os::UioLineRef> line{};
    const std::optional<os::UioLine> ordinal = ring->line();
    const auto claims = [&ordinal](const proto::IrqBinding& b) {
        return b.line == *ordinal;
    };
    const bool free_line = ordinal
        && terms_.doorbells.line_in_pool(*ordinal)
        && std::ranges::none_of(irqs, claims);
    if (free_line) {
        if (auto opened = source_().open_line(*ordinal)) {
            download_line_.emplace(std::move(*opened));
            line = download_line_->borrow();
        }
    }
    if (!writer->bind(*lend, line)) {
        download_line_.reset();
        counts_.lane_refusals.add();
        return;
    }
    counts_.lane_grants.add();
}

OcramFrameGrant CoreBuilder::grant_frame_lane_(const proto::SelectUses& selects) const noexcept {
    if (!selects.lane_may_play(proto::LinkSel::Io))
        return OcramFrameGrant{};
    const std::optional<hal::ocram::LaneShape> shape = ocram_.lane_shape();
    if (!shape || !OcramFrameGrant::playable_on(*shape))
        return OcramFrameGrant{};
    const std::optional<hal::ocram::RingLend> lend = ocram_.lend_lane();
    if (!lend)
        return OcramFrameGrant{};
    return OcramFrameGrant{.lend = *lend, .shape = shape, .ide_frames = ocram_.ide_frames()};
}

void CoreBuilder::grant_replies_(BuiltCore& slot) const noexcept {
    if (!slot.frame_lane.granted() || !evt_pump_ || !evt().wired())
        return;
    const std::optional<hal::ocram::RingLend> lend = ocram_.lend_replies();
    if (!lend || !lend->lent())
        return;
    slot.replies = std::make_unique<OcramReplyReader>(*evt_pump_, *lend);
    slot.frame_lane.captures = true;
}

void CoreBuilder::grant_reply_ring_(
    FabricGeneration fabric_gen,
    proto::BuildGeneration gen
) noexcept {
    if (evt().built_as(gen))
        return;
    if (!evt().retire())
        return;
    const std::optional<hal::ocram::RingLend> lend = ocram_.lend_replies();
    if (!lend)
        return;
    evt().install(LwLendKey{}, OcramEvt{.ring = *lend}, LwGrantStamp::built_as(gen, fabric_gen));
}

bool CoreBuilder::captures_built_() const noexcept {
    return std::ranges::any_of(held_, [this](const CoreBay::Lease& l) noexcept {
        return l != nullptr && l->gen == gen_ && l->frame_lane.captures;
    });
}

void CoreBuilder::drop_ocram_lane_(Lane writer) noexcept {
    if (writer)
        writer->unbind();
    download_line_.reset();
}

bool CoreBuilder::sector_on_mailbox_(const cores::CoreProfile& profile) const noexcept {
    return profile.sector_program.has_value()
        && ocram_sector().wired()
        && evt().wired()
        && ocram_.sector_rings().has_value();
}

void CoreBuilder::grant_ocram_sector_(
    std::span<const proto::IrqBinding> irqs,
    const cores::CoreProfile& profile,
    FabricGeneration fabric_gen,
    proto::BuildGeneration gen,
    proto::BindGeneration conf_gen
) noexcept {
    if (!ocram_sector().wired())
        return;
    if (!ocram_sector().retire()) {
        counts_.sector_refusals.add();
        return;
    }
    if (!sector_on_mailbox_(profile))
        return;
    const svc::disc::ISectorProgram& program = *profile.sector_program;
    const std::optional<OcramHostEnable::SectorRings> rings = ocram_.sector_rings();
    const std::optional<OcramHostEnable::SectorLends> lends = ocram_.lend_sector();
    const std::optional<os::UioLine> line = rings ? rings->evt.line() : std::nullopt;
    const bool fits = rings
        && lends
        && line
        && rings->shape.names(program.slot())
        && rings->shape.frame().bytes()
            == program.frame_bytes().window_count(proto::BlockCount{1u});
    const bool free_line = line
        && terms_.doorbells.line_in_pool(*line)
        && std::ranges::none_of(irqs, [&line](const proto::IrqBinding& b) {
                               return b.line == *line;
                           });

    if (!fits || !free_line || !evt().retire()) {
        counts_.sector_refusals.add();
        return;
    }
    auto opened = source_().open_line(*line);
    if (!opened) {
        counts_.sector_refusals.add();
        return;
    }

    const std::array<MountSlot, SectorGrantBody::kCards> mounts = rings->mounts
            && lends->mount.lent()
        ? grant_mounts_(*rings->mounts, profile)
        : std::array<MountSlot, SectorGrantBody::kCards>{};
    const bool any_mount = std::ranges::any_of(mounts, &MountSlot::granted);
    evt().install(
        LwLendKey{},
        OcramEvt{.ring = lends->evt, .line = std::move(*opened)},
        LwGrantStamp::built_as(gen, fabric_gen)
    );
    ocram_sector().install(
        LwLendKey{},
        OcramSector{
            .ring = lends->ring,
            .program = profile.sector_program,
            .frame = rings->shape.frame(),
            .mount = any_mount ? lends->mount : hal::ocram::RingLend{},
            .mounts = mounts,
            .bind_records = rings->bind_records,
            .events = rings->events,
            .conf_gen = conf_gen
        },
        LwGrantStamp::built_as(gen, fabric_gen)
    );

    if (rings->events)
        ocram_.bind_events();
    counts_.sector_grants.add();
}

std::array<MountSlot, SectorGrantBody::kCards> CoreBuilder::grant_mounts_(
    const OcramHostEnable::MountRings& rings,
    const cores::CoreProfile& profile
) noexcept {
    std::array<MountSlot, SectorGrantBody::kCards> got{};
    const hal::ocram::Words room = rings.ring.words();
    for (std::size_t i = 0; i < got.size(); ++i) {
        const std::optional<hal::ocram::SectorShape>& shape = rings.slots[i];
        if (!shape)
            continue;
        const auto save = std::ranges::find_if(profile.slots, [&](const auto& s) noexcept {
            return shape->names(s.index.block_slot());
        });
        const bool admitted = save != profile.slots.end()
            && save->writable
            && save->role == cores::SlotRole::Save
            && !(profile.sector_program && shape->names(profile.sector_program->slot()))
            && hal::ocram::RecordHeader::frame(
                   hal::ocram::SlotArg::of(hal::ocram::kMountSlots[i]),
                   shape->frame()
               )
                    .extent()
                <= room;
        const bool slot_taken = std::ranges::any_of(got, [&](const MountSlot& g) noexcept {
            return g.granted() && save != profile.slots.end() && g.slot == save->index.block_slot();
        });
        if (!admitted || slot_taken) {
            counts_.card_refusals.add();
            continue;
        }
        got[i] = MountSlot{
            .arg = hal::ocram::SlotArg::of(hal::ocram::kMountSlots[i]),
            .slot = save->index.block_slot(),
            .frame = shape->frame()
        };
        counts_.card_grants.add();
    }
    return got;
}

void CoreBuilder::grant_osd_(
    std::span<const proto::AxiLwDecl> lw,
    const cores::CoreProfile& profile,
    FabricGeneration fabric_gen,
    proto::BuildGeneration gen,
    hal::LwPresence lw_presence
) noexcept {
    if (!osd().wired())
        return;
    if (!std::ranges::any_of(lw, may_carry_pads))
        return;
    if (!served_(proto::DirEntryKind::Osd)) {
        counts_.osd_refusals.add();
        return;
    }

    if (!osd().retire()) {
        counts_.osd_refusals.add();
        return;
    }

    if (profile.host.front_end) {
        counts_.osd_refusals.add();
        return;
    }
    for (auto hit = next_directory_(lw, lw_presence); hit;
         hit = next_directory_(hit->rest, lw_presence)) {
        auto got = grant_osd(hit->dir, hit->decl);
        if (!got)
            continue;
        osd().install(LwLendKey{}, std::move(*got), LwGrantStamp::built_as(gen, fabric_gen));
        counts_.osd_grants.add();
        attach_enable_header_(hit->dir);
        return;
    }
    counts_.osd_refusals.add();
}

Ex<LwOsd> CoreBuilder::grant_osd(const Directory& dir, const proto::AxiLwDecl& decl) noexcept {
    auto block = proto::link::find_osd_block(dir.image, decl.size);
    if (!block)
        return std::unexpected(block.error());
    auto regs = dir.win.map<hal::OsdBlock>(block->offset);
    if (!regs)
        return std::unexpected(regs.error());
    const hal::RegWord id = regs->read(hal::OsdBlock::Reg::Id);
    if (id != hal::RegWord{hal::OsdBlock::kId}) {
        return std::unexpected(id.refusal(Errc::bad_format, ERR_SITE()));
    }
    return LwOsd{.regs = std::move(*regs), .block = *block};
}

void CoreBuilder::grant_sys_(
    std::span<const proto::IrqBinding> irqs,
    std::span<const proto::AxiLwDecl> lw,
    FabricGeneration fabric_gen,
    proto::BuildGeneration gen,
    hal::LwPresence lw_presence
) noexcept {
    if (!sys().wired())
        return;
    if (!std::ranges::any_of(lw, may_carry_pads))
        return;
    if (!served_(proto::DirEntryKind::Sys)) {
        counts_.sys_refusals.add();
        return;
    }

    if (!sys().retire()) {
        counts_.sys_refusals.add();
        return;
    }

    const std::optional<os::UioLine> sector_line = sector().built_as(gen_)
        ? std::optional{sector().held()->block.line.line}
        : std::nullopt;
    for (auto hit = next_directory_(lw, lw_presence); hit;
         hit = next_directory_(hit->rest, lw_presence)) {
        auto got = grant_sys(hit->dir, hit->decl, source_(), terms_.doorbells, irqs, sector_line);
        if (!got)
            continue;
        pin_sys_line_(got->block.line.line);
        sys().install(LwLendKey{}, std::move(*got), LwGrantStamp::built_as(gen, fabric_gen));
        counts_.sys_grants.add();
        attach_enable_header_(hit->dir);
        return;
    }
    counts_.sys_refusals.add();
}

Ex<LwSys> CoreBuilder::grant_sys(
    const Directory& dir,
    const proto::AxiLwDecl& decl,
    hal::IDoorbellSource& src,
    const hal::DoorbellPolicy& policy,
    std::span<const proto::IrqBinding> taken,
    std::optional<os::UioLine> held
) noexcept {
    auto found = proto::link::find_sys_block(dir.image, decl);
    if (!found)
        return std::unexpected(found.error());
    const proto::link::SysBlockDecl& block = *found;

    const hal::LwOffset at = decl.offset.plus(block.offset);
    if (block.line.cause != at) {
        return std::unexpected(block.line.cause.refusal(Errc::dt_missing, ERR_SITE()));
    }
    if (!policy.line_in_pool(block.line.line)) {
        return std::unexpected(
            Error{Errc::slot_range, ERR_SITE(), os::to_ordinal(block.line.line)}
        );
    }

    if (held == block.line.line || std::ranges::any_of(taken, [&](const proto::IrqBinding& b) {
            return b.line == block.line.line;
        })) {
        return std::unexpected(Error{Errc::busy, ERR_SITE(), os::to_ordinal(block.line.line)});
    }
    auto regs = dir.win.map<hal::SysBlock>(block.offset);
    if (!regs)
        return std::unexpected(regs.error());
    const hal::RegWord id = regs->read(hal::SysBlock::Reg::Id);
    if (id != hal::RegWord{hal::SysBlock::kId}) {
        return std::unexpected(id.refusal(Errc::bad_format, ERR_SITE()));
    }
    auto line = src.open_line(block.line.line);
    if (!line)
        return std::unexpected(line.error());
    return LwSys{.regs = std::move(*regs), .line = std::move(*line), .block = block};
}

void CoreBuilder::grant_words_(
    std::span<const proto::AxiLwDecl> lw,
    FabricGeneration fabric_gen,
    proto::BuildGeneration gen,
    hal::LwPresence lw_presence
) noexcept {

    if (!stage().retire()) {
        std::fprintf(
            stderr,
            "mister: the LW WORDS block is not granted: the last build's STAGE "
            "lease is still out, so this build has no WORDS roles\n"
        );
        return;
    }
    release_stage_();
    if (words_ && words_->carved()) {
        std::fprintf(
            stderr,
            "mister: the LW WORDS block is not granted: a role of the last build "
            "is still carved to another seat, so this build has no WORDS roles\n"
        );
        return;
    }
    stage_.reset();
    words_.reset();
    if (!std::ranges::any_of(lw, may_carry_pads))
        return;
    if (!served_(proto::DirEntryKind::Words))
        return;
    std::optional<Error> refusal{};
    bool read_one = false;
    for (auto hit = next_directory_(lw, lw_presence); hit;
         hit = next_directory_(hit->rest, lw_presence)) {
        read_one = true;
        auto got = grant_words(hit->dir, hit->decl);
        if (!got) {
            if (got.error().code != Errc::not_found || !refusal)
                refusal = got.error();
            continue;
        }
        words_.emplace(std::move(*got));
        words_->stamp() = LwGrantStamp::built_as(gen, fabric_gen);
        attach_enable_header_(hit->dir);
        std::fprintf(
            stderr,
            "mister: the LW WORDS block is granted: %s roles\n",
            words_->roles().count().text().c_str()
        );
        carve_stage_();
        return;
    }
    say_words_refused(read_one, refusal);
}

Ex<LwWords> CoreBuilder::grant_words(const Directory& dir, const proto::AxiLwDecl& decl) noexcept {
    using hal::WordsBlock;
    auto found = proto::link::find_words_block(dir.image, decl.size);
    if (!found)
        return std::unexpected(found.error());
    auto regs = dir.win.map<WordsBlock>(found->offset);
    if (!regs)
        return std::unexpected(regs.error());

    hal::WordRoleTableWords words{};
    const std::span<hal::RegWord> table{words};
    table.front() = regs->read(WordsBlock::Reg::Count);
    const auto end = infra::affine::end_of<hal::WordRoleIndex>(
        hal::WordRoleCount::of(table.front()).value_or(hal::WordRoleCount{})
    );
    for (hal::WordRoleIndex i{}; i < end; i += hal::WordRoleCount{1}) {
        const auto entry = i.entry_in(table);
        entry.front() = regs->read(WordsBlock::descriptor_of(i));
        entry.back() = regs->read(WordsBlock::offset_of(i));
    }
    auto roles = proto::link::WordRoleTable::decode(table);
    if (!roles)
        return std::unexpected(roles.error());
    return LwWords{std::move(*regs), *found, *roles};
}

void CoreBuilder::carve_stage_() noexcept {
    using proto::WordDir;
    using proto::WordRole;
    using proto::WordUse;
    using Main = infra::seat_owner::Main;
    if (!words_)
        return;
    if (!words_->roles().find(WordRole{WordUse::StageDoorbell})) {
        std::fprintf(
            stderr,
            "mister: the WORDS table lists no StageDoorbell role: ROM images "
            "stay on the link\n"
        );
        return;
    }
    auto doorbell = words_->carve<Main>(WordRole{WordUse::StageDoorbell});
    auto done = words_->carve<Main>(WordRole{WordUse::StageDone});
    auto base = words_->carve<Main>(WordRole{WordUse::StageBase});
    auto size = words_->carve<Main>(WordRole{WordUse::StageSize});
    const bool whole = doorbell
        && done
        && base
        && size
        && doorbell->dir() == WordDir::Write
        && done->dir() == WordDir::Read
        && base->dir() == WordDir::Read
        && size->dir() == WordDir::Read;
    if (whole) {
        stage_.emplace(
            StageWords{std::move(*doorbell), std::move(*done), std::move(*base), std::move(*size)}
        );
        return;
    }
    std::fprintf(
        stderr,
        "mister: the WORDS table's STAGE set is not whole (four roles: "
        "doorbell written, done, base and size read): ROM images stay on the link\n"
    );

    if (doorbell)
        words_->home(std::move(*doorbell));
    if (done)
        words_->home(std::move(*done));
    if (base)
        words_->home(std::move(*base));
    if (size)
        words_->home(std::move(*size));
}

void CoreBuilder::carve_disks_(BuiltCore& slot) noexcept {
    using proto::WordDir;
    using proto::WordRole;
    using proto::WordUse;
    home_disks_(slot);

    if (!words_ || !words_->stamp().names(gen_))
        return;
    for (const proto::DiskProtocolRow& row : proto::kDiskProtocols) {
        if (!slot.disk_servants[row.protocol])
            continue;
        DiskWords& w = slot.disk_words[row.protocol];
        w.request = carve_rt_(WordRole{WordUse::DiskRequest, row.protocol}, WordDir::Read);
        w.fifo = carve_rt_(WordRole{WordUse::DiskFifo, row.protocol}, WordDir::Read);
        w.standing = carve_rt_(WordRole{WordUse::DiskStanding, row.protocol}, WordDir::Write);
    }
}

std::optional<RtWord> CoreBuilder::carve_rt_(proto::WordRole role, proto::WordDir dir) noexcept {
    const std::optional<hal::WordRoleIndex> at = words_->roles().find(role);
    if (!at || words_->roles().entry(*at).dir != dir)
        return std::nullopt;
    auto got = words_->carve<infra::seat_owner::RT>(role);
    if (!got)
        return std::nullopt;
    return std::move(*got);
}

void CoreBuilder::home_disks_(BuiltCore& slot) noexcept {
    for (const proto::DiskProtocolRow& row : proto::kDiskProtocols) {
        DiskWords& w = slot.disk_words[row.protocol];
        for (std::optional<RtWord>* held : {&w.request, &w.fifo, &w.standing}) {
            if (*held && words_)
                words_->home(std::move(**held));
            held->reset();
        }
    }
}

void CoreBuilder::release_stage_() noexcept {
    if (!stage_)
        return;
    words_->home(std::move(stage_->doorbell));
    words_->home(std::move(stage_->done));
    words_->home(std::move(stage_->base));
    words_->home(std::move(stage_->size));
    stage_.reset();
}

void CoreBuilder::pin_sys_line_(os::UioLine line) noexcept {
    if (terms_.doorbell_cpus.empty() || terms_.doorbell_nodes.node_prefix.empty())
        return;

    const auto name = terms_.doorbell_nodes.node_name(line);
    if (!name) {
        counts_.sys_pin_refusals.add();
        return;
    }
    const hal::IrqPin pin{.action = name->view(), .cpus = terms_.doorbell_cpus};
    if (hal::pin_irq_affinity(pin, terms_.proc_root).outcome != hal::IrqPinOutcome::Applied) {
        counts_.sys_pin_refusals.add();
    }
}

void CoreBuilder::count_lease_hold(bool long_hold, Lane writer) noexcept {
    if (long_hold) {
        counts_.lease_long_holds.add();
    } else {
        counts_.lease_holds.add();
    }
    publish_counts_(writer);
}

CoreBuilder::GrantedWindows CoreBuilder::grant_windows(const cores::CoreProfile& profile) noexcept {
    GrantedWindows grant{};

    ApertureWindowMap<seat_owner::Main> board_maps{terms_.aperture_node};
    CoreWindowMap window_map{terms_.aperture, board_maps};

    const std::size_t n = std::min(profile.windows.size(), cores::kMaxCoreWindows);
    for (std::size_t i = 0; i < n; ++i) {
        const cores::CoreWindowDecl& row = profile.windows[i];
        GrantedWindows::Row& out = grant.rows[i];
        out.name = row.region.name;

        if (row.feeds_pcm && grant.fed_ring.has_value()) {
            counts_.window_refusals.add();
            continue;
        }
        auto mem = window_map.map(row.region);
        if (!mem) {
            counts_.window_refusals.add();
            continue;
        }
        if (row.feeds_pcm) {
            grant.fed_ring.emplace(std::move(*mem));
            out.fed = infra::OptRef<cores::IPcmFeed>{terms_.feeder};
            continue;
        }
        out.mapped.emplace(std::move(*mem));
    }
    return grant;
}

cores::CoreWindowGrant CoreBuilder::adopt_windows(
    BuiltCore& slot,
    GrantedWindows windows
) noexcept {
    cores::CoreWindowGrant grant{};
    for (std::size_t i = 0; i < windows.rows.size(); ++i) {
        GrantedWindows::Row& row = windows.rows[i];
        grant.rows[i].name = row.name;

        if (row.mapped) {
            slot.windows[i].emplace(std::move(*row.mapped));
            grant.rows[i].window = infra::OptRef<cores::ICoreWindow>{*slot.windows[i]};
            continue;
        }

        grant.rows[i].feed = row.fed;
    }
    slot.fed_ring = std::move(windows.fed_ring);
    return grant;
}

void CoreBuilder::empty_slot_(BuiltCore& slot) noexcept {
    slot.core.reset();
    slot.save_store.reset();
    slot.disk_servants = {};
    slot.replies.reset();
    slot.frame_lane = {};
    slot.pcm_source = {};
    slot.slot_servants = {};
    for (std::optional<CoreWindow>& window : slot.windows)
        window.reset();
    slot.fed_ring.reset();
    slot.routes = SessionRoutes{};
    slot.gen = {};
}

void CoreBuilder::free_(proto::CoreBaySlot slot, Lane writer) noexcept {
    BuiltCore& b = *held_[slot];

    home_disks_(b);
    empty_slot_(b);
    held_[slot].reset();
    counts_.frees.add();
    publish_counts_(writer);
}

void CoreBuilder::publish_counts_(Lane writer) noexcept {
    if (writer)
        counts_.lane_busy = writer->counts().busy;
    counts_cell_.publish(counts_);
}

}
