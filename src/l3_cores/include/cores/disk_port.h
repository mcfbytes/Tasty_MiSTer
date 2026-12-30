// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "cores/disk_ports.h"
#include "cores/mount_state.h"
#include "proto/disk_notice.h"
#include "proto/disk_poll_program.h"
#include "proto/disk_protocol_row.h"
#include "proto/drive_speed.h"
#include "proto/types.h"

namespace mister::proto::link {
class Link;
}

namespace mister::cores {

class IDiskPort {
public:
    virtual ~IDiskPort() = default;

    virtual void service_rt(
        proto::link::Link& link,
        const proto::DiskPollProgram& poll
    ) noexcept = 0;

    virtual void order_bind(proto::DiskUnit unit, std::string_view path) noexcept = 0;

    [[nodiscard]] virtual MountState bind_answer(proto::DiskUnit unit) noexcept = 0;

    [[nodiscard]] virtual bool bound_read_only(proto::DiskUnit) const noexcept { return false; }

    virtual void abandon_command() noexcept = 0;

    virtual void abandon_command_on(proto::DiskUnit unit) noexcept = 0;

    virtual void order_notice(proto::DiskNotice) noexcept {}

    virtual void order_speed(proto::DriveSpeed) noexcept {}

    virtual void order_trays(proto::DiskUnits) noexcept {}

protected:
    IDiskPort() = default;
    IDiskPort(const IDiskPort&) = default;
    IDiskPort& operator=(const IDiskPort&) = default;
};

}
