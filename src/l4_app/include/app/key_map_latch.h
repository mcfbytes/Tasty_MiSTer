// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/seat.h"
#include "proto/conf_switches.h"
#include "proto/link_op.h"

namespace mister::app {

class KeyMapLatch {
    TASTY_SEAT_RESIDENT(Main);

public:
    void bound(proto::ConfSwitches sent) noexcept {
        TASTY_SEAT_BODY(KeyMapLatch);
        bound_ = sent;
        held_ = sent;
    }

    void unbound() noexcept {
        TASTY_SEAT_BODY(KeyMapLatch);
        bound_.reset();
    }

    [[nodiscard]] std::optional<proto::LinkOp::SetKeyMap> next(
        proto::ConfSwitches in_force
    ) const noexcept {
        TASTY_SEAT_BODY(KeyMapLatch);
        if (!bound_)
            return std::nullopt;
        const proto::ConfSwitches masked = in_force.with_direct_video_of(*bound_);
        if (masked == held_)
            return std::nullopt;
        return proto::LinkOp::SetKeyMap{.conf = masked};
    }

    [[nodiscard]] std::optional<proto::ConfSwitches> bound_word() const noexcept {
        TASTY_SEAT_BODY(KeyMapLatch);
        return bound_;
    }

    void took(const proto::LinkOp::SetKeyMap& op) noexcept {
        TASTY_SEAT_BODY(KeyMapLatch);
        held_ = op.conf;
    }

private:
    std::optional<proto::ConfSwitches> bound_{};
    proto::ConfSwitches held_{};
};

}
