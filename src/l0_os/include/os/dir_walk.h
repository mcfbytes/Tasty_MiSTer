// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dirent.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::os {

class DirWalk {
    TASTY_SEAT_EXEMPT(component);

public:
    enum class Kind : std::uint8_t { Unknown, Regular, Directory, Link, Other };

    struct Entry {
        std::string_view name{};
        Kind kind = Kind::Unknown;
    };

    [[nodiscard]] static Ex<DirWalk> open(const char* path) noexcept;

    [[nodiscard]] Ex<std::optional<Entry>> next() noexcept;

private:
    struct Close {
        void operator()(::DIR* dir) const noexcept { (void)::closedir(dir); }
    };

    explicit DirWalk(::DIR* dir) noexcept : dir_(dir) {}

    std::unique_ptr<::DIR, Close> dir_;
};

}
