// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/ide_servant.h"

#include <cstddef>

#include "svc/vfs.h"

namespace mister::cores::ide {

IdeServant::IdeServant(
    const IdeBus& bus,
    infra::OptRef<const svc::Vfs> vfs,
    std::span<const svc::DiskFormatRow> formats,
    infra::OptRef<proto::link::IReplySource> replies
) noexcept
    : replies_(replies),
      channels_(std::optional<IdeBus>{bus}, vfs, formats, replies) {}

MountState IdeServant::bind(proto::DiskUnit unit, std::string_view path) noexcept {
    TASTY_SEAT_BODY(IdeServant);
    return channels_.bind(unit, path);
}

proto::DiskAct IdeServant::start(
    const proto::user_io::PollFrame& block,
    std::span<std::byte, proto::kDiskActBytes> bytes
) noexcept {
    TASTY_SEAT_BODY(IdeServant);
    IdeChannelIndex at = last_ ? last_->next() : IdeChannelIndex{};
    for (std::size_t i = 0; i < IdeChannelIndex::kCount; ++i, at = at.next()) {
        const infra::OptRef<IdeChannel> channel = channels_.find(at);
        if (!channel)
            continue;
        const proto::DiskAct act = channel->start(block, bytes);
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
    if (!open_)
        return proto::DiskAct::none();
    const infra::OptRef<IdeChannel> channel = channels_.find(*open_);

    const proto::DiskAct act = channel ? channel->resume(bytes) : proto::DiskAct::none();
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

void IdeServant::release() noexcept {
    TASTY_SEAT_BODY(IdeServant);
    channels_.release();
    last_.reset();
    open_.reset();
}

}
