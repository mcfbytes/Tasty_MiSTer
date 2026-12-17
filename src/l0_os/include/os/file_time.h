// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/stat.h>

#include <chrono>

#include "os/timespec.h"

namespace mister::os {

[[nodiscard]] inline std::chrono::sys_time<std::chrono::nanoseconds> mtime_of(
    const struct stat& st
) noexcept {
    return std::chrono::sys_time<std::chrono::nanoseconds>{of_timespec(st.st_mtim)};
}

}
