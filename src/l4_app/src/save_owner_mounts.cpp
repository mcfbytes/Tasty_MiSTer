// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_owner_mounts.h"

#include <algorithm>
#include <cstddef>
#include <string>

#include "app/config_rel.h"
#include "app/mount_ask.h"
#include "app/ui_request.h"
#include "proto/link_op.h"
#include "proto/mailbox_poll.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

[[nodiscard]] MountAsk save_ask(proto::SlotIndex slot, const PathText& path) noexcept {
    return MountAsk{
        .which = path.empty() ? UiRequest::Kind::UnmountImage : UiRequest::Kind::MountImage,
        .index = slot.io_index(),
        .path = path,
        .tag = proto::kUncaused,
        .servant = MountAsk::Servant::Save
    };
}

}

SaveOwnerMounts::Images SaveOwnerMounts::images_of(
    const cores::SaveOwners& owners,
    const cores::SaveOwnersRow& row,
    const Naming& names
) {
    Images images{};
    const auto dir = core_saves_dir(names.folder);
    if (dir.empty())
        return images;
    for (std::size_t i = 0; i < images.size(); ++i) {
        Image& image = images[i];
        image.slot = owners.owners[i].slot;
        const std::string name = row.file_of(owners, i, names.picked);
        if (!image.slot || name.empty())
            continue;
        std::string path{dir.view()};
        path.append(name).append(".sav");
        const auto same = [&path](const Image& earlier) {
            return earlier.path.view() == path;
        };
        if (std::ranges::any_of(images, same))
            continue;
        if (!image.path.assign(path))
            image.path = {};
    }
    return images;
}

void SaveOwnerMounts::begin_session() noexcept {
    TASTY_SEAT_BODY(SaveOwnerMounts);
    drop();
    (void)reader_.take_if_changed(owners_);
}

void SaveOwnerMounts::drop() noexcept {
    TASTY_SEAT_BODY(SaveOwnerMounts);
    taken_.reset();
    plan_.reset();
}

void SaveOwnerMounts::take_(const cores::SaveOwners& owners, const Facts& facts) {
    if (taken_ == owners.gen)
        return;
    taken_ = owners.gen;
    const std::string picked = read_remembered_path(vfs_, facts.stem, facts.row.named_by);
    plan_ = Plan{
        .gen = owners.gen,
        .images = images_of(owners, facts.row, {.folder = facts.folder.view(), .picked = picked})
    };
}

void SaveOwnerMounts::step(const Facts& facts, MountQueue& mounts, MountQueue::Host& host) {
    TASTY_SEAT_BODY(SaveOwnerMounts);
    if (const auto fresh = reader_.take_if_changed(owners_))
        take_(*fresh, facts);
    if (!plan_ || !mounts.idle())
        return;

    for (Image& image : plan_->images) {
        if (image.cleared)
            continue;
        image.cleared = true;
        if (!image.slot || mounts.mounted_path(*image.slot).empty())
            continue;
        mounts.on_mount_image(host, save_ask(*image.slot, PathText{}));
        return;
    }
    for (Image& image : plan_->images) {
        if (image.asked)
            continue;
        image.asked = true;
        if (!image.slot || image.path.empty())
            continue;
        mounts.on_mount_image(host, save_ask(*image.slot, image.path));
        return;
    }

    const proto::LinkOp::MailboxWrite ack{
        .opcode = facts.row.ack,
        .poll = proto::MailboxPoll::Keep,
        .gen = facts.gen,
        .words = {plan_->gen.word(), {}, {}}
    };
    if (inbox_.push(ack))
        plan_.reset();
}

}
