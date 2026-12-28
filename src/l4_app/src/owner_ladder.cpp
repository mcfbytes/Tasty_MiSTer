// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/owner_ladder.h"

#include <chrono>
#include <cstdio>
#include <utility>

#include "cores/ladder_context.h"
#include "infra/prelude.h"

namespace mister::app {

OwnerLadder::OwnerLadder(
    const LinkTxChannel<SeatTag::Main>& inbox,
    LadderStateCell& cell,
    OwnerTally& tally,
    const svc::Vfs& vfs,
    const os::IClock& clock
) noexcept
    : inbox_(inbox),
      cell_(cell),
      tally_(tally),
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

bool OwnerLadder::arm(
    const MountAsk& ask,
    const cores::CoreFactory& row,
    cores::ILadderHost& host,
    const cores::CoreFolders& folders
) {
    TASTY_SEAT_BODY(OwnerLadder);
    const cores::LadderContext ctx{
        .vfs = vfs_,
        .host = host,
        .clock = clock_,
        .last_dir = last_dir_,
        .noreset = noreset_,
        .slot_paths = slot_paths_,
        .games = games_,
        .drive_sounds = drive_sounds_,
        .arm = cores::LadderContext::MountArm{ask.index, ask.path.view()},
        .folders = folders
    };
    ladder_ = row.has_ladder() ? row.make_ladder(row.profile, ctx) : nullptr;
    if (ladder_ == nullptr)
        return false;

    last_dir_.assign(ladder_->carry().last_dir);
    kind_ = LadderKind::Mount;
    moved_ = true;
    owed_ = ContentOwed{ask.which, ask.tag};
    index_ = ask.index;
    tally_.ladders_run.add();
    publish_(true);
    return true;
}

OwnerLadder::Step OwnerLadder::step() {
    TASTY_SEAT_BODY(OwnerLadder);
    if (ladder_ == nullptr)
        return {};
    const std::uint32_t before = inbox_.ring().pushed();
    const infra::Tally loaded = ladder_->report().assets_loaded;
    const infra::Tally missing = ladder_->report().bios_missing;
    const infra::Tally refused = ladder_->report().asset_refusals;
    auto r = ladder_->step();
    if (ladder_->report().asset_refusals != refused)
        report_refusal_();
    moved_ = inbox_.ring().pushed() != before;
    tally_.files_loaded.add(ladder_->report().assets_loaded.since(loaded));
    const bool bios_missing = ladder_->report().bios_missing != missing;
    if (!r) {
        return {finish_(false), bios_missing};
    }
    if (*r) {
        return {finish_(true), bios_missing};
    }
    publish_(true);
    return {std::nullopt, bios_missing};
}

void OwnerLadder::report_refusal_() const noexcept {
    const std::string_view path = ladder_->refused_path();
    const Error e = ladder_->last_refusal();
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

void OwnerLadder::report_unread_save_() const noexcept {
    const auto bound = std::chrono::duration_cast<std::chrono::milliseconds>(cores::kSaveLoadBound);
    std::fprintf(
        stderr,
        "mister: ladder: the core did not read its mounted save within %lld ms; reset "
        "released without it\n",
        static_cast<long long>(bound.count())
    );
}

std::optional<OwnerLadder::Ended> OwnerLadder::finish_(bool ok) {
    if (ladder_ == nullptr)
        return std::nullopt;
    if (!ok)
        tally_.ladder_failures.add();
    publish_(false);

    const cores::LadderCarry carry = ladder_->carry();
    last_dir_.assign(carry.last_dir);
    noreset_ = carry.noreset;
    games_ = carry.games;
    drive_sounds_ = carry.drive_sounds;
    for (std::size_t i = 0; i < carry.slot_paths.size() && i < slot_paths_.size(); ++i)
        slot_paths_[i] = carry.slot_paths[i];
    const cores::BootLadder::Report rep = ladder_->report();
    if (rep.savestate_hold_expired)
        tally_.savestate_hold_expiries.add();
    if (rep.save_load_expired) {
        tally_.save_load_expiries.add();
        report_unread_save_();
    }

    const bool touched = kind_ == LadderKind::Mount || rep.save_mounted || rep.save_detached;
    ladder_.reset();
    moved_ = false;
    kind_ = LadderKind::None;
    return Ended{
        .ok = ok,
        .touched = touched,
        .index = index_,
        .owed = std::exchange(owed_, ContentOwed{})
    };
}

void OwnerLadder::publish_(bool live) {
    LadderCell rec{};
    if (ladder_ != nullptr) {
        rec.report = ladder_->report();
        rec.pc = ladder_->pc();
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
    noreset_ = false;
    games_ = {};
    drive_sounds_ = false;
    for (std::string& p : slot_paths_)
        p.clear();
}

bool OwnerLadder::arm_start(
    const CoreName& core_name,
    cores::LadderContext::CoreStartArm start,
    cores::ILadderHost& host,
    const cores::CoreFolders& folders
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
        .host = host,
        .clock = clock_,
        .last_dir = {},
        .noreset = false,
        .arm = start,
        .folders = folders
    };
    ladder_ = row->make_ladder(row->profile, ctx);
    if (ladder_ == nullptr)
        return false;
    kind_ = LadderKind::Start;
    owed_ = ContentOwed{};
    index_ = sp.save ? sp.save->slot : proto::IoIndex{};
    last_dir_.assign(ladder_->carry().last_dir);
    moved_ = true;
    tally_.ladders_run.add();
    publish_(true);
    return true;
}

bool OwnerLadder::arm_core(
    std::optional<proto::ResetEdge> reset,
    std::string_view config,
    const cores::CoreFactory& row,
    cores::ILadderHost& host,
    ContentOwed owed,
    const cores::CoreFolders& folders
) {
    TASTY_SEAT_BODY(OwnerLadder);
    if (ladder_ != nullptr || !row.has_ladder())
        return false;
    cores::LadderContext ctx{
        .vfs = vfs_,
        .host = host,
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
    tally_.ladders_run.add();
    publish_(true);
    return true;
}

}
