// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/dir_watch.h"

namespace mister::svc::input {

class HotplugWatch {
public:
    TASTY_SEAT_RESIDENT(Input);

    [[nodiscard]] static Ex<HotplugWatch> open(std::string_view dir);

    [[nodiscard]] Ex<void> on_ready();

    bool pending() const noexcept { return pending_; }

    bool take_pending() noexcept {
        const bool p = pending_;
        pending_ = false;
        return p;
    }

    int fd() const noexcept { return watch_.fd(); }

private:
    explicit HotplugWatch(os::DirWatch watch) noexcept : watch_(std::move(watch)) {}

    os::DirWatch watch_;
    bool pending_ = false;
};

}
