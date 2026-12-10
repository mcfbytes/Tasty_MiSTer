// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/first_boot_notice.h"

#include <cstddef>
#include <span>

#include "app/recents/ui_write_lane.h"
#include "ui/page_context.h"
#include "svc/vfs.h"

namespace mister::ui {

bool FirstBootNotice::pending(const svc::Vfs& files) noexcept {
    TASTY_SEAT_BODY(FirstBootNotice);
    if (!seen_)
        seen_ = files.probe().file_exists(kMarkerRel);
    return !*seen_;
}

void FirstBootNotice::dismiss(const svc::Vfs& files, app::recents::UiWriteLane& writes) noexcept {
    TASTY_SEAT_BODY(FirstBootNotice);
    if (!pending(files))
        return;
    seen_ = true;
    (void)writes.arm(kMarkerRel, std::span<const std::byte>{});
}

bool FirstBootNotice::pending_in(const PageContext& ctx) noexcept {
    return ctx.first_boot && ctx.files && ctx.first_boot->pending(*ctx.files);
}

void FirstBootNotice::dismiss_in(const PageContext& ctx) noexcept {
    if (!ctx.first_boot || !ctx.files || !ctx.writes)
        return;
    ctx.first_boot->dismiss(*ctx.files, *ctx.writes);
}

}
