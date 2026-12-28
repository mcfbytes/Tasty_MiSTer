// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>

#include "proto/types.h"

namespace mister::cores {

class MglDrives {
public:
    struct Start {
        proto::IoIndex index{};
        proto::IoIndex slot{};
        friend constexpr bool operator==(const Start&, const Start&) = default;
    };

    constexpr MglDrives() noexcept = default;

    [[nodiscard]] static constexpr MglDrives below(proto::IoIndex end) noexcept {
        return MglDrives{end};
    }

    [[nodiscard]] constexpr MglDrives starting(const Start& start) const noexcept {
        MglDrives with = *this;
        for (std::optional<Start>& s : with.starts_) {
            if (s)
                continue;
            s = start;
            break;
        }
        return with;
    }

    [[nodiscard]] constexpr bool declared() const noexcept { return end_.has_value(); }

    [[nodiscard]] constexpr std::optional<proto::IoIndex> drive_of(
        proto::FileSlotDigit d
    ) const noexcept {
        if (!end_ || d.io_index() >= *end_)
            return std::nullopt;
        return d.io_index();
    }

    [[nodiscard]] constexpr std::optional<proto::IoIndex> start_of(
        proto::FileSlotDigit d
    ) const noexcept {
        for (const std::optional<Start>& s : starts_)
            if (s && s->index == d.io_index())
                return s->slot;
        return std::nullopt;
    }

    friend constexpr bool operator==(const MglDrives&, const MglDrives&) = default;

private:
    explicit constexpr MglDrives(proto::IoIndex end) noexcept : end_{end} {}

    std::optional<proto::IoIndex> end_{};
    std::array<std::optional<Start>, 2> starts_{};
};

}
