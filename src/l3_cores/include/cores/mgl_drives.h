// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "proto/types.h"

namespace mister::cores {

class MglDrives {
public:
    constexpr MglDrives() noexcept = default;

    [[nodiscard]] static constexpr MglDrives below(proto::IoIndex end) noexcept {
        return MglDrives{end};
    }

    [[nodiscard]] constexpr bool declared() const noexcept { return end_.has_value(); }

    [[nodiscard]] constexpr std::optional<proto::IoIndex> drive_of(
        proto::FileSlotDigit d
    ) const noexcept {
        if (!end_ || d.io_index() >= *end_)
            return std::nullopt;
        return d.io_index();
    }

    friend constexpr bool operator==(const MglDrives&, const MglDrives&) = default;

private:
    explicit constexpr MglDrives(proto::IoIndex end) noexcept : end_{end} {}

    std::optional<proto::IoIndex> end_{};
};

}
