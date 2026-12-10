// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/error.h"
#include "infra/prelude.h"
#include "svc/input/gun_point.h"
#include "svc/input/gun_range.h"
#include "svc/input/quirk_id.h"
#include "svc/input/vid_pid_key.h"

namespace mister::svc::input {

struct ButtonMap;

struct GunCal {
    GunRange x{};
    GunRange y{};

    [[nodiscard]] constexpr bool usable() const noexcept { return x.spans() && y.spans(); }

    [[nodiscard]] static constexpr GunCal of(GunPoint aim) noexcept {
        return GunCal{GunRange::of(aim.x), GunRange::of(aim.y)};
    }

    [[nodiscard]] constexpr GunCal widened(GunPoint aim) const noexcept {
        return GunCal{x.widened(aim.x), y.widened(aim.y)};
    }

    [[nodiscard]] static Ex<GunCal> decode(const ButtonMap& map);
    [[nodiscard]] ButtonMap encode() const;

    [[nodiscard]] static std::optional<GunCal> defaults_for(QuirkId quirk) noexcept;

    [[nodiscard]] static std::optional<GunCal> defaults_for(
        QuirkId quirk,
        VidPidKey device
    ) noexcept;
    friend constexpr bool operator==(GunCal, GunCal) = default;
};

}
