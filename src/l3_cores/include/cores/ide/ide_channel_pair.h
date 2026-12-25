// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "cores/ide/ide_bus.h"
#include "cores/ide/ide_channel.h"
#include "cores/ide/ide_channel_index.h"
#include "cores/mount_state.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/link/reply_source.h"
#include "proto/types.h"
#include "svc/disk_format_row.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores::ide {

class IdeChannelPair {
    TASTY_SEAT_RESIDENT(Io);

public:
    using Channels = infra::
        IndexedArray<std::optional<IdeChannel>, IdeChannelIndex::kCount, IdeChannelIndex>;

    IdeChannelPair(
        const std::optional<IdeBus>& bus,
        infra::OptRef<const svc::Vfs> vfs,
        std::span<const svc::DiskFormatRow> formats,
        infra::OptRef<proto::link::IReplySource> replies = {}
    ) noexcept;

    IdeChannelPair(const IdeChannelPair&) = delete;
    IdeChannelPair& operator=(const IdeChannelPair&) = delete;
    IdeChannelPair(IdeChannelPair&&) = delete;
    IdeChannelPair& operator=(IdeChannelPair&&) = delete;

    [[nodiscard]] infra::OptRef<IdeChannel> find(IdeChannelIndex at) noexcept;

    [[nodiscard]] MountState bind(proto::DiskUnit unit, std::string_view path) noexcept;

    void release() noexcept;

    [[nodiscard]] auto begin() noexcept { return channels_.begin(); }

    [[nodiscard]] auto end() noexcept { return channels_.end(); }

    [[nodiscard]] const std::optional<IdeChannel>& at(IdeChannelIndex index) const noexcept {
        return channels_[index];
    }

private:
    Channels channels_{};
};

}
