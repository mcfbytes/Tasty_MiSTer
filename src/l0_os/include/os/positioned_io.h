// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"
#include "os/host_types.h"
#include "os/types.h"

namespace mister::os {

enum class Advice : std::uint8_t { Sequential, WillNeed };

[[nodiscard]] Ex<infra::ByteCount> pread_at(
    const UniqueFd& fd,
    std::span<std::byte> dst,
    FileOffset at
) noexcept;

[[nodiscard]] Ex<infra::ByteCount> pwrite_at(
    const UniqueFd& fd,
    std::span<const std::byte> src,
    FileOffset at
) noexcept;

[[nodiscard]] Ex<void> advise(
    const UniqueFd& fd,
    FileOffset at,
    FileSize len,
    Advice advice
) noexcept;

[[nodiscard]] Ex<FileSize> file_size(const UniqueFd& fd) noexcept;

[[nodiscard]] Ex<void> set_len(const UniqueFd& fd, FileSize size) noexcept;

[[nodiscard]] Ex<void> cut_to_empty(const UniqueFd& fd) noexcept;

[[nodiscard]] Ex<void> set_modified(const UniqueFd& fd, std::chrono::sys_seconds when) noexcept;

}
