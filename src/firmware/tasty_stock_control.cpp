// SPDX-License-Identifier: GPL-3.0-or-later
#include "tasty_stock_control.h"

#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/parse_int.h"
#include "infra/prelude.h"
#include "os/clock.h"
#include "os/delay.h"
#include "os/dir_walk.h"
#include "os/process_id.h"
#include "os/timespec.h"

namespace mister::fw {

namespace {

bool deadline_passed(os::MonoInstant deadline) noexcept {
    return os::steady_now() >= deadline;
}

void sleep_poll_slice(os::MonoInstant deadline) noexcept {
    constexpr std::chrono::milliseconds kPollSlice{50};
    os::sleep_until(std::min(os::steady_now() + kPollSlice, deadline));
}

void sleep_grace(std::chrono::seconds grace) noexcept {
    os::sleep_until(os::steady_now() + grace);
}

}

Ex<bool> StockControl::stop() const noexcept {
    auto walk = os::DirWalk::open("/proc");
    if (!walk)
        return std::unexpected(walk.error());
    std::array<std::optional<os::ProcessId>, 16> pids{};
    std::size_t n = 0;
    for (auto entry = walk->next(); entry && *entry; entry = walk->next()) {
        const std::string_view name = (*entry)->name;
        if (name.empty() || name.front() < '1' || name.front() > '9')
            continue;
        const auto raw = infra::parse_int<int>(name);
        if (!raw)
            continue;
        const auto pid = os::ProcessId::of(*raw);
        if (!pid || pid->is_self() || !stock_.names(*pid))
            continue;
        if (n < pids.size())
            pids[n++] = pid;
    }
    for (std::size_t i = 0; i < n; ++i)
        (void)pids[i]->terminate();
    constexpr std::chrono::seconds kTermGrace{2};
    constexpr std::chrono::seconds kKillGrace{3};
    if (n != 0)
        sleep_grace(kTermGrace);
    for (std::size_t i = 0; i < n; ++i) {
        if (pids[i]->presence() == os::ProcessId::Presence::Alive)
            (void)pids[i]->kill_now();
    }
    const os::MonoInstant deadline = os::steady_now() + kKillGrace;
    for (std::size_t i = 0; i < n; ++i) {
        while (pids[i]->presence() == os::ProcessId::Presence::Alive && !deadline_passed(deadline))
            sleep_poll_slice(deadline);
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (pids[i]->presence() != os::ProcessId::Presence::Gone)
            return false;
    }
    return true;
}

}
