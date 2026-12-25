// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/card_facts.h"
#include "os/cpu_ticks.h"
#include "os/disk_space.h"
#include "os/host_types.h"
#include "os/kernel_release.h"
#include "os/mem_info.h"
#include "os/mount_row.h"
#include "os/time_facts.h"

namespace mister::os {

struct HostProbePaths {
    TASTY_SEAT_EXEMPT(component);
    std::string_view proc = "/proc";
    std::string_view sys = "/sys";

    std::string_view card_device = "/sys/block/mmcblk0";

    std::string_view zone_file = "/media/fat/linux/timezone";
    std::string_view rtc = "/dev/rtc0";

    std::string_view ntp_pid_file = "/var/run/ntpd.pid";

    std::string_view media = "/media";
};

[[nodiscard]] Ex<Uptime> parse_uptime(std::string_view proc_uptime) noexcept;
[[nodiscard]] Ex<MemInfo> parse_meminfo(std::string_view proc_meminfo) noexcept;

[[nodiscard]] Ex<std::span<CpuTicks>> parse_cpu_ticks(
    std::string_view proc_stat,
    std::span<CpuTicks> out
) noexcept;

[[nodiscard]] Ex<std::span<MountRow>> parse_mountinfo(
    std::string_view mountinfo,
    std::span<MountRow> out
) noexcept;

[[nodiscard]] Ex<Uptime> read_uptime(const HostProbePaths& paths) noexcept;
[[nodiscard]] Ex<MemInfo> read_meminfo(const HostProbePaths& paths) noexcept;
[[nodiscard]] Ex<std::span<CpuTicks>> read_cpu_ticks(
    const HostProbePaths& paths,
    std::span<CpuTicks> out
) noexcept;

[[nodiscard]] std::optional<CpuKhz> read_cpu_khz(const HostProbePaths& paths) noexcept;
[[nodiscard]] Ex<std::span<MountRow>> read_mounts(
    const HostProbePaths& paths,
    std::span<MountRow> out
) noexcept;

[[nodiscard]] Ex<DiskSpace> local_space(std::string_view mount_point) noexcept;

[[nodiscard]] std::optional<CardFacts> read_card(const HostProbePaths& paths) noexcept;

[[nodiscard]] TimeFacts read_time_facts(const HostProbePaths& paths) noexcept;

[[nodiscard]] KernelRelease read_kernel_release() noexcept;

}
