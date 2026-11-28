// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdio>
#include <string_view>

#include "hal/thread_map.h"
#include "os/types.h"
#include "os/writeback_paths.h"
#include "os/writeback_probe.h"

namespace mister::fw {

void warn_writeback_cpumask(
    const os::WritebackProbe& wb,
    os::CpuId rt_cpu,
    os::CpuSet housekeeping,
    const char* prog,
    std::FILE* out
) noexcept;

void tasty_warn_record_writeback(std::string_view record, const hal::ThreadMap& threads) noexcept;

void tasty_warn_record_writeback(
    std::string_view record,
    const hal::ThreadMap& threads,
    os::WritebackPaths paths,
    std::FILE* out
) noexcept;

}
