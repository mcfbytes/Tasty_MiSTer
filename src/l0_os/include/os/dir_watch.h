// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "infra/enum_set.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"

namespace mister::os {

enum class DirEvent : std::uint8_t {
    Modified,
    Created,
    Deleted,
    Written,
    MovedIn,
    Overflowed,
    kCount,
};
using DirEvents = infra::EnumSet<DirEvent>;

class DirWatch {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] static Ex<DirWatch> open(std::string_view dir, DirEvents watched);

    [[nodiscard]] Ex<bool> drain(DirEvents edges) noexcept;

    [[nodiscard]] Ex<bool> drain(DirEvents edges, std::string_view name) noexcept;

    [[nodiscard]] int fd() const noexcept { return inotify_.get(); }

private:
    explicit DirWatch(UniqueFd inotify) noexcept : inotify_(std::move(inotify)) {}

    [[nodiscard]] Ex<bool> drain_(DirEvents edges, std::optional<std::string_view> name) noexcept;

    UniqueFd inotify_;
};

}
