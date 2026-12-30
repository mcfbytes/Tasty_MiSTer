// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/ide_servant.h"

#include <cstddef>

#include "cores/ide/ide_poll.h"
#include "svc/vfs.h"

namespace mister::cores::ide {

IdeServant::IdeServant(
    const IdeBus& bus,
    infra::OptRef<const svc::Vfs> vfs,
    std::span<const svc::DiskFormatRow> formats,
    infra::OptRef<proto::link::IReplySource> replies
) noexcept
    : replies_(replies),
      vfs_(vfs),
      channels_(std::optional<IdeBus>{bus}, vfs, formats),
      cdda_(bus.cdda) {}

MountState IdeServant::bind(proto::DiskUnit unit, std::string_view path) noexcept {
    TASTY_SEAT_BODY(IdeServant);
    const MountState bound = channels_.bind(unit, path);

    if (bound == MountState::Done
        && !path.empty()
        && vfs_
        && !vfs_->open(path, svc::OpenMode::Read))
        return MountState::Failed;
    return bound;
}

proto::DiskAct IdeServant::start(
    const proto::user_io::PollFrame& block,
    std::span<std::byte, proto::kDiskActBytes> bytes
) noexcept {
    TASTY_SEAT_BODY(IdeServant);
    music_open_ = false;
    const proto::ReplyWord head = block.reply(proto::ReplyIndex{});

    if (cdda_ && head.intersects(cdda_->request)) {
        const infra::OptRef<AtapiDrive> drive = channels_.playing_drive();
        if (drive && egress_.stage(*drive)) {
            music_open_ = true;
            return egress_.next_act(cdda_->at, bytes);
        }
        if (!head.intersects(kIdeRequests))
            return proto::DiskAct::none();
    }
    IdeChannelIndex at = last_ ? last_->next() : IdeChannelIndex{};
    for (std::size_t i = 0; i < IdeChannelIndex::kCount; ++i, at = at.next()) {
        const infra::OptRef<IdeChannel> channel = channels_.find(at);
        if (!channel)
            continue;
        const proto::DiskAct act = channel->start(block, bytes, replies_);
        if (act.kind() == proto::DiskAct::Kind::None)
            continue;
        last_ = at;
        open_ = at;
        return act;
    }
    return proto::DiskAct::none();
}

proto::DiskAct IdeServant::resume(std::span<std::byte, proto::kDiskActBytes> bytes) noexcept {
    TASTY_SEAT_BODY(IdeServant);
    if (music_open_ && cdda_) {
        const proto::DiskAct act = egress_.next_act(cdda_->at, bytes);
        music_open_ = act.kind() != proto::DiskAct::Kind::None;
        return act;
    }
    if (!open_)
        return proto::DiskAct::none();
    const infra::OptRef<IdeChannel> channel = channels_.find(*open_);

    const proto::DiskAct act = channel ? channel->resume(bytes, {}, replies_)
                                       : proto::DiskAct::none();
    if (act.kind() == proto::DiskAct::Kind::None)
        open_.reset();
    return act;
}

infra::OptRef<const proto::link::CaptureTally> IdeServant::capture_tally() const noexcept {
    TASTY_SEAT_BODY(IdeServant);
    if (!replies_)
        return {};
    return infra::OptRef<const proto::link::CaptureTally>{replies_->tally()};
}

void IdeServant::notice(proto::DiskNotice which) noexcept {
    TASTY_SEAT_BODY(IdeServant);
    switch (which) {
        case proto::DiskNotice::Reset:
            channels_.restore_volumes();
            break;
        case proto::DiskNotice::OsdShown:
        case proto::DiskNotice::Leaving:
        case proto::DiskNotice::Restarting:
        case proto::DiskNotice::Started:
        case proto::DiskNotice::kCount:
            break;
    }
}

void IdeServant::set_trays(proto::DiskUnits removable) noexcept {
    TASTY_SEAT_BODY(IdeServant);
    channels_.set_trays(removable);
}

void IdeServant::release() noexcept {
    TASTY_SEAT_BODY(IdeServant);
    channels_.release();
    egress_.clear();
    music_open_ = false;
    last_.reset();
    open_.reset();
}

}
