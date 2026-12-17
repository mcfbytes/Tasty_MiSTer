// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/first_boot_notice.h"

#include <cstddef>
#include <span>

#include "app/recents/ui_write_lane.h"
#include "ui/page_context.h"

namespace mister::ui {

bool FirstBootNotice::pending(const app::recents::UiWriteLane& writes) noexcept {
    TASTY_SEAT_BODY(FirstBootNotice);
    if (!seen_)
        seen_ = writes.holds(kMarkerRel);
    return !*seen_;
}

void FirstBootNotice::dismiss(app::recents::UiWriteLane& writes) noexcept {
    TASTY_SEAT_BODY(FirstBootNotice);
    if (!pending(writes))
        return;
    seen_ = true;
    (void)writes.arm(kMarkerRel, std::span<const std::byte>{});
}

bool FirstBootNotice::pending_in(const PageContext& ctx) noexcept {
    return ctx.first_boot && ctx.writes && ctx.first_boot->pending(*ctx.writes);
}

void FirstBootNotice::dismiss_in(const PageContext& ctx) noexcept {
    if (!ctx.first_boot || !ctx.writes)
        return;
    ctx.first_boot->dismiss(*ctx.writes);
}

}
