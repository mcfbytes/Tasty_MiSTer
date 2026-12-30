// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/servant_mounts.h"

#include <string>
#include <string_view>

#include "app/mount_ask.h"
#include "infra/prelude.h"
#include "svc/card_dirs.h"
#include "svc/confine_under.h"
#include "svc/games_home.h"

namespace mister::app {

namespace {

[[nodiscard]] MountAsk servant_ask(
    proto::SlotIndex slot,
    std::string_view path,
    MountAsk::Servant kind
) noexcept {
    MountAsk ask{
        .which = UiRequest::Kind::MountImage,
        .index = slot.io_index(),
        .tag = proto::kUncaused,
        .servant = kind
    };

    if (!ask.path.assign(path))
        ask.path = {};
    return ask;
}

}

void ServantMounts::begin_session() noexcept {
    TASTY_SEAT_BODY(ServantMounts);
    control_due_ = os::Deadline::immediate();
    remount_owed_.reset();
    repulse_due_.reset();
    own_mount_.reset();
    (void)remount_reader_.take_if_changed(remount_);
    (void)reads_reader_.take_if_changed(reads_);

    seen_ = {};
}

std::string ServantMounts::directory_of(const cores::ControlSlot& row, const Facts& facts) {
    if (row.root == cores::ControlSlot::Root::SharedFolder && !facts.shared_folder.empty())
        return std::string(facts.shared_folder);
    std::string dir{svc::kGamesPrefix};
    dir.append(facts.folders.save.view());
    dir.push_back('/');
    dir.append(row.subdir);
    return dir;
}

std::optional<MountAsk> ServantMounts::step(const Facts& facts, const MountQueue& mounts) {
    TASTY_SEAT_BODY(ServantMounts);
    if (facts.folders.save.empty())
        return std::nullopt;

    if (const auto asked = remount_reader_.take_if_changed(remount_))
        remount_owed_ = *asked;

    if (!facts.profile.grants.has(cores::Grant::Servants))
        return facts.idle ? step_remount_(facts) : std::nullopt;

    if (facts.profile.repulse.declared())
        if (const std::optional<MountAsk> ask = step_repulse_(facts, mounts))
            return ask;
    if (!facts.idle)
        return std::nullopt;
    if (const std::optional<MountAsk> ask = step_remount_(facts))
        return ask;
    return step_control_(facts, mounts);
}

std::optional<MountAsk> ServantMounts::step_remount_(const Facts& facts) {
    if (!remount_owed_)
        return std::nullopt;
    const cores::RemountAsked owed = *remount_owed_;
    remount_owed_.reset();
    if (owed.path.empty())
        return std::nullopt;
    if (facts.profile.grants.has(cores::Grant::Servants)) {
        const MountAsk ask = servant_ask(owed.slot, owed.path.view(), MountAsk::Servant::Image);
        if (ask.path.empty())
            return std::nullopt;
        return ask;
    }
    const std::string home = svc::find_games_dir(facts.folders.home.view(), vfs_);
    const Ex<std::string> path = svc::ConfineRoot{home}.confine(vfs_, owed.path.view());
    MountAsk ask{.index = owed.slot.io_index(), .tag = proto::kUncaused};
    if (!path || !ask.path.assign(*path)) {
        refused_names_.add();
        return std::nullopt;
    }
    return ask;
}

std::optional<MountAsk> ServantMounts::step_control_(const Facts& facts, const MountQueue& mounts) {
    if (!control_due_.expired(clock_))
        return std::nullopt;
    control_due_ = os::Deadline::in(clock_, kControlPeriod);
    for (const cores::ControlSlot& row : facts.profile.control_slots) {

        if (mounts.announced(row.slot))
            continue;
        const std::string dir = directory_of(row, facts);
        if (row.announce == cores::ControlSlot::Announce::WhenDirectory
            && !vfs_.probe().dir_exists(dir))
            continue;
        const MountAsk ask = servant_ask(row.slot, dir, MountAsk::Servant::Control);
        if (ask.path.empty())
            continue;

        control_due_ = os::Deadline::immediate();
        return ask;
    }
    return std::nullopt;
}

std::optional<MountAsk> ServantMounts::step_repulse_(const Facts& facts, const MountQueue& mounts) {
    const cores::RepulseRule& rule = facts.profile.repulse;
    if (const auto now = reads_reader_.take_if_changed(reads_)) {
        if (now->mount != seen_.mount) {
            const bool own = own_mount_ == now->mount;
            own_mount_.reset();
            repulse_due_.reset();
            if (now->translated && !own)
                repulse_due_ = os::Deadline::in(clock_, rule.after);
        }
        seen_ = *now;
    }

    if (own_mount_ && facts.idle)
        own_mount_.reset();
    if (!repulse_due_ || !repulse_due_->expired(clock_) || !facts.idle)
        return std::nullopt;
    repulse_due_.reset();
    if (!seen_.translated || seen_.data_reads > rule.unread_reads)
        return std::nullopt;
    const MountAsk ask = servant_ask(
        rule.slot,
        mounts.mounted_path(rule.slot),
        MountAsk::Servant::Image
    );
    if (ask.path.empty())
        return std::nullopt;
    own_mount_ = seen_.mount.next();
    return ask;
}

}
