// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "proto/types.h"

namespace mister::svc {

struct FileFacts {

    struct Id {
        std::uint64_t device = 0;
        std::uint64_t inode = 0;

        friend constexpr bool operator==(Id, Id) = default;
    };
    enum class Kind : std::uint8_t { File, Dir, Other };

    Id id{};
    Kind kind{};
    proto::FileSize size{};
    std::chrono::sys_seconds modified{};
    bool owner_may_write = false;
};

}
