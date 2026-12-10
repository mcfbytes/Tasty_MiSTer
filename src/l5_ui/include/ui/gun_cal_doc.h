// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <string_view>

#include "app/input/device_roster.h"
#include "infra/seat.h"
#include "svc/input/gun_point.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

class GunCalDoc final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Corners {
        svc::input::GunPoint top_left{};
        svc::input::GunPoint bottom_right{};
    };

    [[nodiscard]] static std::optional<GunCalDoc> of_corners(
        const app::input::RosterEntry& device,
        std::string_view core,
        Corners aims
    );

    [[nodiscard]] static bool forget(
        const app::input::RosterEntry& device,
        std::string_view core,
        app::recents::UiWriteLane& writes
    );

    GunCalDoc(GunCalDoc&&) noexcept;
    GunCalDoc& operator=(GunCalDoc&&) noexcept;
    ~GunCalDoc();

    [[nodiscard]] bool save(app::recents::UiWriteLane& writes) const;

private:
    struct Impl;
    explicit GunCalDoc(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

}
