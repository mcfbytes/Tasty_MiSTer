// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/disk_turns.h"

#include <optional>

namespace mister::app {

void DiskTurns::deal(proto::DiskProtocolSet dealt) noexcept {
    TASTY_SEAT_BODY(DiskTurns);
    dealt_ = dealt;
    holder_ = proto::DiskProtocol::None;
    holder_ = next_();
    spent_ = false;
}

bool DiskTurns::dealt(proto::DiskProtocol relay) const noexcept {
    TASTY_SEAT_BODY(DiskTurns);
    return dealt_.contains(relay);
}

bool DiskTurns::begin(proto::DiskProtocol relay) noexcept {
    TASTY_SEAT_BODY(DiskTurns);
    if (relay != holder_)
        return false;
    spent_ = true;
    return true;
}

bool DiskTurns::pass_idle(proto::DiskProtocol relay) noexcept {
    TASTY_SEAT_BODY(DiskTurns);
    if (idle_passed_ || relay != holder_)
        return false;
    idle_passed_ = true;
    pass_();
    return true;
}

void DiskTurns::close_round() noexcept {
    TASTY_SEAT_BODY(DiskTurns);
    pass_();
    idle_passed_ = false;
}

void DiskTurns::pass_() noexcept {
    if (!spent_)
        return;
    holder_ = next_();
    spent_ = false;
}

proto::DiskProtocol DiskTurns::next_() const noexcept {
    bool past = false;
    std::optional<proto::DiskProtocol> first{};
    for (const proto::DiskProtocolRow& row : proto::kDiskProtocols) {
        if (dealt_.contains(row.protocol)) {
            if (past)
                return row.protocol;
            if (!first)
                first = row.protocol;
        }
        if (row.protocol == holder_)
            past = true;
    }
    return first.value_or(holder_);
}

}
