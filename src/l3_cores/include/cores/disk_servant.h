// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "cores/drive_tally.h"
#include "cores/load_notice.h"
#include "cores/mount_state.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"
#include "proto/disk_act.h"
#include "proto/disk_notice.h"
#include "proto/drive_speed.h"
#include "proto/link/capture_tally.h"
#include "proto/disk_protocol.h"
#include "proto/disk_protocol_row.h"
#include "proto/types.h"
#include "proto/user_io/poll_frame.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores {

class IDiskServant {
public:
    virtual ~IDiskServant() = default;

    [[nodiscard]] virtual MountState bind(proto::DiskUnit unit, std::string_view path) noexcept = 0;

    [[nodiscard]] virtual bool read_only(proto::DiskUnit) const noexcept { return false; }

    [[nodiscard]] virtual proto::DiskAct start(
        const proto::user_io::PollFrame& block,
        std::span<std::byte, proto::kDiskActBytes> bytes
    ) noexcept = 0;

    [[nodiscard]] virtual proto::DiskAct resume(
        std::span<std::byte, proto::kDiskActBytes> bytes
    ) noexcept = 0;

    [[nodiscard]] virtual proto::DiskAct start_wide(
        const proto::user_io::PollFrame& block,
        std::span<std::byte, proto::kDiskSlotBytes> bytes
    ) noexcept {
        return start(block, bytes.first<proto::kDiskActBytes>());
    }

    [[nodiscard]] virtual proto::DiskAct resume_wide(
        std::span<std::byte, proto::kDiskSlotBytes> bytes
    ) noexcept {
        return resume(bytes.first<proto::kDiskActBytes>());
    }

    virtual void notice(proto::DiskNotice) noexcept {}

    [[nodiscard]] virtual bool owes_leaving() const noexcept { return false; }

    [[nodiscard]] virtual std::optional<proto::DiskAct::NotBefore> next_turn() const noexcept {
        return std::nullopt;
    }

    virtual void set_speed(proto::DriveSpeed) noexcept {}

    virtual void set_trays(proto::DiskUnits) noexcept {}

    virtual void release() noexcept = 0;

    [[nodiscard]] virtual proto::DiskAct standing() const noexcept {
        return proto::DiskAct::none();
    }

    [[nodiscard]] virtual ServantNotice take_notice() noexcept { return ServantNotice::None; }

    [[nodiscard]] virtual std::optional<DriveTally> tally() const noexcept { return std::nullopt; }

    [[nodiscard]] virtual infra::OptRef<const proto::link::CaptureTally>
    capture_tally() const noexcept {
        return {};
    }

protected:
    IDiskServant() = default;
    IDiskServant(const IDiskServant&) = default;
    IDiskServant& operator=(const IDiskServant&) = default;
};

using DiskServantSet = infra::
    IndexedArray<std::unique_ptr<IDiskServant>, proto::DiskProtocol::kCount, proto::DiskProtocol>;

}
