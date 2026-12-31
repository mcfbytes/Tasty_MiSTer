// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "proto/disk_protocol.h"
#include "proto/disk_protocol_row.h"

namespace mister::app {

class DiskTurns {
    TASTY_SEAT_RESIDENT(RT);

public:
    void deal(proto::DiskProtocolSet dealt) noexcept;

    [[nodiscard]] bool dealt(proto::DiskProtocol relay) const noexcept;

    [[nodiscard]] bool begin(proto::DiskProtocol relay) noexcept;

    [[nodiscard]] bool pass_idle(proto::DiskProtocol relay) noexcept;

    void close_round() noexcept;

private:
    void pass_() noexcept;

    [[nodiscard]] proto::DiskProtocol next_() const noexcept;

    proto::DiskProtocolSet dealt_{};
    proto::DiskProtocol holder_ = proto::DiskProtocol::None;
    bool spent_ = false;
    bool idle_passed_ = false;
};

}
