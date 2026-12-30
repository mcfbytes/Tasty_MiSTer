// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "cores/disk_servant.h"
#include "cores/ide/cdda_egress.h"
#include "cores/ide/ide_bus.h"
#include "cores/ide/cdda_port.h"
#include "cores/ide/ide_channel.h"
#include "cores/ide/ide_channel_index.h"
#include "cores/ide/ide_channel_pair.h"
#include "cores/mount_state.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/disk_act.h"
#include "proto/disk_notice.h"
#include "proto/disk_protocol_row.h"
#include "proto/link/capture_tally.h"
#include "proto/link/reply_source.h"
#include "proto/types.h"
#include "proto/user_io/poll_frame.h"
#include "svc/disk_format_row.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores::ide {

class IdeServant final : public IDiskServant {
    TASTY_SEAT_RESIDENT(Io);

public:
    IdeServant(
        const IdeBus& bus,
        infra::OptRef<const svc::Vfs> vfs,
        std::span<const svc::DiskFormatRow> formats,
        infra::OptRef<proto::link::IReplySource> replies = {}
    ) noexcept;
    IdeServant(const IdeServant&) = delete;
    IdeServant& operator=(const IdeServant&) = delete;
    IdeServant(IdeServant&&) = delete;
    IdeServant& operator=(IdeServant&&) = delete;

    [[nodiscard]] MountState bind(proto::DiskUnit unit, std::string_view path) noexcept override;
    [[nodiscard]] proto::DiskAct start(
        const proto::user_io::PollFrame& block,
        std::span<std::byte, proto::kDiskActBytes> bytes
    ) noexcept override;
    [[nodiscard]] proto::DiskAct resume(
        std::span<std::byte, proto::kDiskActBytes> bytes
    ) noexcept override;
    void release() noexcept override;

    void notice(proto::DiskNotice which) noexcept override;
    void set_trays(proto::DiskUnits removable) noexcept override;
    [[nodiscard]] infra::OptRef<const proto::link::CaptureTally>
    capture_tally() const noexcept override;

    [[nodiscard]] const std::optional<IdeChannel>& channel_of(IdeChannelIndex at) const noexcept {
        return channels_.at(at);
    }

private:
    infra::OptRef<proto::link::IReplySource> replies_;
    infra::OptRef<const svc::Vfs> vfs_;
    IdeChannelPair channels_;
    std::optional<CddaPort> cdda_;
    CddaEgress egress_{};
    bool music_open_ = false;

    std::optional<IdeChannelIndex> last_{};
    std::optional<IdeChannelIndex> open_{};
};

}
