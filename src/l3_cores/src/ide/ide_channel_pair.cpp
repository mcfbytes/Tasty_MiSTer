// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/ide_channel_pair.h"

#include <array>
#include <cstddef>

#include "cores/ide/ide_drive_pair.h"
#include "cores/ide/ide_types.h"
#include "svc/vfs.h"

namespace mister::cores::ide {

namespace {

constexpr std::array<IdeDriveSelect, 2> kDrives{IdeDriveSelect::Master, IdeDriveSelect::Slave};

}

IdeChannelPair::IdeChannelPair(
    const std::optional<IdeBus>& bus,
    infra::OptRef<const svc::Vfs> vfs,
    std::span<const svc::DiskFormatRow> formats
) noexcept {
    if (!bus)
        return;
    IdeChannelIndex at{};
    for (std::size_t i = 0; i < IdeChannelIndex::kCount; ++i, at = at.next()) {
        const infra::OptRef<const IdeChannelRow> row = at.row_in(bus->channels);
        if (!row)
            break;
        channels_[at].emplace(*row, vfs, formats, bus->geometry);
    }
}

infra::OptRef<IdeChannel> IdeChannelPair::find(IdeChannelIndex at) noexcept {
    TASTY_SEAT_BODY(IdeChannelPair);
    const auto held = channels_.find(at);
    if (!held || !*held)
        return {};
    return infra::opt_ref_of(&**held);
}

MountState IdeChannelPair::bind(proto::DiskUnit unit, std::string_view path) noexcept {
    TASTY_SEAT_BODY(IdeChannelPair);
    for (std::optional<IdeChannel>& channel : channels_) {
        if (!channel)
            continue;
        for (const IdeDriveSelect drive : kDrives) {
            if (channel->row().units.at(drive) != unit)
                continue;
            channel->configure(drive, path);
            return MountState::Done;
        }
    }
    return MountState::Failed;
}

void IdeChannelPair::set_trays(proto::DiskUnits removable) noexcept {
    TASTY_SEAT_BODY(IdeChannelPair);
    for (std::optional<IdeChannel>& channel : channels_) {
        if (!channel)
            continue;
        const DrivePair<proto::DiskUnit>& units = channel->row().units;
        channel->set_trays(
            {.master = removable.contains(units.master), .slave = removable.contains(units.slave)}
        );
    }
}

infra::OptRef<AtapiDrive> IdeChannelPair::playing_drive() noexcept {
    TASTY_SEAT_BODY(IdeChannelPair);
    for (std::optional<IdeChannel>& channel : channels_) {
        if (!channel)
            continue;
        if (const infra::OptRef<AtapiDrive> drive = channel->playing_drive())
            return drive;
    }
    return {};
}

void IdeChannelPair::release() noexcept {
    TASTY_SEAT_BODY(IdeChannelPair);
    for (std::optional<IdeChannel>& channel : channels_)
        if (channel)
            channel->release();
}

void IdeChannelPair::restore_volumes() noexcept {
    TASTY_SEAT_BODY(IdeChannelPair);
    for (std::optional<IdeChannel>& channel : channels_)
        if (channel)
            channel->restore_volumes();
}

}
