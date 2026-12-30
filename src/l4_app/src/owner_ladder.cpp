// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/owner_ladder.h"

#include <chrono>
#include <cstdio>
#include <utility>

#include "cores/disc_folder_rule.h"
#include "cores/ladder_context.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"

namespace mister::app {

OwnerLadder::OwnerLadder(
    LadderStateCell& cell,
    const svc::Vfs& vfs,
    const os::IClock& clock
) noexcept
    : cell_(cell),
      vfs_(vfs),
      clock_(clock) {}

bool OwnerLadder::live() const noexcept {
    TASTY_SEAT_BODY(OwnerLadder);
    return ladder_ != nullptr;
}

bool OwnerLadder::moved() const noexcept {
    TASTY_SEAT_BODY(OwnerLadder);
    return moved_;
}

bool OwnerLadder::start_armed() const noexcept {
    TASTY_SEAT_BODY(OwnerLadder);
    return kind_ == LadderKind::Start;
}

bool OwnerLadder::noreset() const noexcept {
    TASTY_SEAT_BODY(OwnerLadder);
    return noreset_;
}

void OwnerLadder::clear_noreset() noexcept {
    TASTY_SEAT_BODY(OwnerLadder);
    noreset_ = false;
}

void OwnerLadder::restore_noreset(bool carried) noexcept {
    TASTY_SEAT_BODY(OwnerLadder);
    noreset_ = carried;
}

std::string OwnerLadder::game_name() const {
    TASTY_SEAT_BODY(OwnerLadder);
    return std::string{infra::basename(last_dir_)};
}

bool OwnerLadder::arm(
    const MountAsk& ask,
    const cores::CoreFactory& row,
    const cores::CoreFolders& folders,
    OwnerTally& tally
) {
    TASTY_SEAT_BODY(OwnerLadder);
    const cores::LadderContext ctx{
        .vfs = vfs_,
        .clock = clock_,
        .last_dir = last_dir_,
        .noreset = noreset_,
        .slot_paths = slot_paths_,
        .games = games_,
        .drive_sounds = drive_sounds_,
        .arm = cores::LadderContext::MountArm{ask.index, ask.path.view(), ask.restart},
        .folders = folders
    };
    ladder_ = row.has_ladder() ? row.make_ladder(row.profile, ctx) : nullptr;
    if (ladder_ == nullptr)
        return false;
    const cores::BootLadder& l = *ladder_;

    last_dir_.assign(l.carry().last_dir);
    mounting_.assign(ask.path.view());
    kind_ = LadderKind::Mount;
    moved_ = true;
    acted_ = false;
    owed_ = ContentOwed{ask.which, ask.tag};
    index_ = ask.index;
    tally.ladders_run.add();
    publish_(true);
    return true;
}

OwnerLadder::Step OwnerLadder::step(IRungHost& host) {
    TASTY_SEAT_BODY(OwnerLadder);
    if (ladder_ == nullptr)
        return {};
    cores::BootLadder& l = *ladder_;
    const std::uint32_t before = host.io().inbox.ring().pushed();
    const infra::Tally loaded = l.report().assets_loaded;
    const infra::Tally missing = l.report().bios_missing;
    const infra::Tally refused = l.report().asset_refusals;
    auto r = l.step(host);
    if (l.report().asset_refusals != refused)
        report_refusal_(l);
    moved_ = host.io().inbox.ring().pushed() != before;
    acted_ = acted_ || moved_;
    host.io().tally.files_loaded.add(l.report().assets_loaded.since(loaded));
    const bool bios_missing = l.report().bios_missing != missing;
    if (!r) {
        return {finish_(false, host.io().tally), bios_missing};
    }
    if (*r) {
        return {finish_(true, host.io().tally), bios_missing};
    }
    publish_(true);
    return {std::nullopt, bios_missing};
}

void OwnerLadder::report_refusal_(const cores::BootLadder& l) noexcept {
    const std::string_view path = l.refused_path();
    const Error e = l.last_refusal();
    std::fprintf(
        stderr,
        "mister: ladder: %.*s was refused by its transfer route before a byte went (code %u "
        "site %u); taken as missing\n",
        static_cast<int>(path.size()),
        path.data(),
        static_cast<unsigned>(e.code),
        infra::line_of(e.site)
    );
}

void OwnerLadder::report_unread_save_() noexcept {
    const auto bound = std::chrono::duration_cast<std::chrono::milliseconds>(cores::kSaveLoadBound);
    std::fprintf(
        stderr,
        "mister: ladder: the core did not read its mounted save within %lld ms; reset "
        "released without it\n",
        static_cast<long long>(bound.count())
    );
}

std::optional<OwnerLadder::Ended> OwnerLadder::finish_(bool ok, OwnerTally& tally) {
    if (ladder_ == nullptr)
        return std::nullopt;
    const cores::BootLadder& l = *ladder_;
    if (!ok)
        tally.ladder_failures.add();
    publish_(false);

    const cores::LadderCarry carry = l.carry();
    last_dir_.assign(carry.last_dir);
    noreset_ = carry.noreset;
    games_ = carry.games;
    drive_sounds_ = carry.drive_sounds;
    for (std::size_t i = 0; i < carry.slot_paths.size() && i < slot_paths_.size(); ++i)
        slot_paths_[i] = carry.slot_paths[i];
    const cores::BootLadder::Report rep = l.report();
    if (rep.savestate_hold_expired)
        tally.savestate_hold_expiries.add();
    if (rep.save_load_expired) {
        tally.save_load_expiries.add();
        report_unread_save_();
    }

    const bool touched = kind_ == LadderKind::Mount || rep.save_mounted || rep.save_detached;
    const bool disc_in = kind_ == LadderKind::Mount && rep.disc_mounted;
    const bool unrestarted = ok
        && disc_in
        && rep.restart_withheld
        && !disc_in_.empty()
        && !cores::DiscFolderRule::one_game(vfs_, disc_in_, mounting_);
    if (disc_in)
        disc_in_ = mounting_;
    ladder_.reset();
    moved_ = false;
    kind_ = LadderKind::None;
    return Ended{
        .ok = ok,
        .touched = touched,
        .acted = acted_,
        .disc_unrestarted = unrestarted,
        .save_unread = rep.save_load_expired,
        .index = index_,
        .owed = std::exchange(owed_, ContentOwed{})
    };
}

void OwnerLadder::publish_(bool live) {
    LadderCell rec{};
    if (ladder_ != nullptr) {
        const cores::BootLadder& l = *ladder_;
        rec.report = l.report();
        rec.pc = l.pc();
    }
    rec.live = live;
    cell_.publish(rec);
}

void OwnerLadder::drop() {
    TASTY_SEAT_BODY(OwnerLadder);
    if (ladder_ != nullptr) {
        publish_(false);
        ladder_.reset();
    }
    moved_ = false;
    kind_ = LadderKind::None;
    last_dir_.clear();
    mounting_.clear();
    disc_in_.clear();
    noreset_ = false;
    games_ = {};
    drive_sounds_ = false;
    for (std::string& p : slot_paths_)
        p.clear();
}

bool OwnerLadder::arm_start(
    const CoreName& core_name,
    cores::LadderContext::CoreStartArm start,
    const cores::CoreFolders& folders,
    OwnerTally& tally
) {
    TASTY_SEAT_BODY(OwnerLadder);
    if (core_name.empty() || ladder_ != nullptr)
        return false;
    const auto row = cores::find_core(core_name.view());
    if (!row || !row->has_ladder())
        return false;
    const cores::StagingPolicy& sp = row->profile.staging;
    const bool start_save = sp.save && !sp.save->start_dir.empty();

    if (!start_save && row->profile.start_assets.empty() && !row->profile.reset.reinits)
        return false;
    const cores::LadderContext ctx{
        .vfs = vfs_,
        .clock = clock_,
        .last_dir = {},
        .noreset = false,
        .arm = start,
        .folders = folders
    };
    ladder_ = row->make_ladder(row->profile, ctx);
    if (ladder_ == nullptr)
        return false;
    const cores::BootLadder& l = *ladder_;
    kind_ = LadderKind::Start;
    owed_ = ContentOwed{};
    index_ = sp.save ? sp.save->slot : proto::IoIndex{};
    last_dir_.assign(l.carry().last_dir);
    moved_ = true;
    acted_ = false;
    tally.ladders_run.add();
    publish_(true);
    return true;
}

bool OwnerLadder::arm_core(
    std::optional<proto::ResetEdge> reset,
    std::string_view config,
    const cores::CoreFactory& row,
    ContentOwed owed,
    const cores::CoreFolders& folders,
    OwnerTally& tally
) {
    TASTY_SEAT_BODY(OwnerLadder);
    if (ladder_ != nullptr || !row.has_ladder())
        return false;
    cores::LadderContext ctx{
        .vfs = vfs_,
        .clock = clock_,
        .last_dir = last_dir_,
        .noreset = noreset_,
        .slot_paths = slot_paths_,
        .games = games_,
        .drive_sounds = drive_sounds_,
        .folders = folders
    };
    if (reset) {
        ctx.arm = cores::LadderContext::ResetArm{*reset};
    } else {
        ctx.arm = cores::LadderContext::RestoreArm{config};
    }
    ladder_ = row.make_ladder(row.profile, ctx);
    if (ladder_ == nullptr)
        return false;
    kind_ = LadderKind::Core;
    owed_ = owed;
    index_ = {};
    moved_ = true;
    acted_ = false;
    tally.ladders_run.add();
    publish_(true);
    return true;
}

}
