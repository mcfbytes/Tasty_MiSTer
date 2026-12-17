// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/seat.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

struct PageContext;

class FirstBootNotice {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::string_view
        kText = "The menu has a new layout - Settings > Find a setting";
    static constexpr std::string_view kMarkerRel = "config/hd_layout_seen";

    [[nodiscard]] bool pending(const app::recents::UiWriteLane& writes) noexcept;

    void dismiss(app::recents::UiWriteLane& writes) noexcept;

    [[nodiscard]] static bool pending_in(const PageContext& ctx) noexcept;
    static void dismiss_in(const PageContext& ctx) noexcept;

private:
    std::optional<bool> seen_{};
};

}
