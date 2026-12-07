// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"
#include "os/process_id.h"

namespace mister::fw {

class InstanceLock {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr const char* kPath = "/run/MiSTer.lock";

    static constexpr std::chrono::milliseconds kPatience{2000};

    [[nodiscard]] static Ex<InstanceLock> take(
        const char* path,
        std::chrono::milliseconds patience
    ) noexcept;

    [[nodiscard]] static std::optional<os::ProcessId> holder(const char* path) noexcept;

    [[nodiscard]] static Ex<std::optional<InstanceLock>> claim(const char* path) noexcept;

    InstanceLock(InstanceLock&&) noexcept = default;
    InstanceLock& operator=(InstanceLock&&) noexcept = default;
    InstanceLock(const InstanceLock&) = delete;
    InstanceLock& operator=(const InstanceLock&) = delete;
    ~InstanceLock() = default;

private:
    explicit InstanceLock(UniqueFd fd) noexcept : fd_(std::move(fd)) {}

    UniqueFd fd_{};
};

}
