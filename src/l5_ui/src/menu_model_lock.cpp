// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_model.h"

#include <utility>

#include "ui/page_context.h"
#include "ui/unlock_page.h"

namespace mister::ui {

void MenuModel::set_menu_knobs(MenuKnobs k) noexcept {
    lock_.set_knobs(k.lock, !lock_seeded_);
    lock_seeded_ = true;
    info_windows_.set_knobs(k.info);
}

void MenuModel::open_unlock_(PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);
    if (!stack_.empty() || !binding_.ui_capable())
        return;

    if (binding_.front_end()) {
        open_root(ctx);
        return;
    }
    stack_.push(make_unlock_page(lock_));
    forget_hd_window_(stack_.top_level());
    if (auto top = stack_.top())
        top->on_enter(ctx);
    seed_navigator();
    arm_auto_pop(ctx);
    repaint_ = true;
}

void MenuModel::raise_info_windows_(PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);

    if (ctx.clock && menu_has_focus())
        lock_.note_open(ctx.clock->now());
    if (auto page = info_windows_.due(ctx, osd_open()))
        raise_overlay(std::move(page), ctx);
}

}
