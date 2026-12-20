// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/coalesced_kick.h"
#include "os/dir_watch.h"

namespace mister::fw {

using ZoneKick = xthread::CoalescedKick<SeatTag::Diag, SeatTag::Main>;

class ZoneWatch {
    TASTY_SEAT_RESIDENT(Diag);

public:
    ZoneWatch(std::string_view zone_file, ZoneKick& kick) noexcept;
    ZoneWatch(const ZoneWatch&) = delete;
    ZoneWatch& operator=(const ZoneWatch&) = delete;

    [[nodiscard]] bool serve() noexcept;

    [[nodiscard]] bool watching() const noexcept { return watch_.has_value() && !lost_; }

    [[nodiscard]] int fd() const noexcept { return watch_ ? watch_->fd() : -1; }

private:
    std::string name_;
    ZoneKick& kick_;
    std::optional<os::DirWatch> watch_;
    bool lost_ = false;
};

}
