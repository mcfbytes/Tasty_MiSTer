// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_model.h"

#include <utility>

#include "app/audio_pump.h"
#include "ui/info_page.h"
#include "ui/page_context.h"
#include "ui/ui_event.h"
#include "ui/unlock_page.h"
#include "ui/usb_wait_page.h"
#include "ui/volume_bar.h"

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

bool MenuModel::volume_pending(const PageContext& ctx) const noexcept {
    return binding_.ui_capable() && ctx.audio && ctx.audio->master_acted();
}

void MenuModel::raise_volume_window_(PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);
    if (!ctx.audio || !ctx.audio->take_master_act())
        return;
    const auto top = stack_.top();
    if (menu_has_focus()
        || hd_open_owed_
        || stack_.key_owner() == PageKeys::Terminal
        || (top && top->facts().loading_bar))
        return;
    raise_overlay(make_text_info_page(volume_window_text(*ctx.audio), kVolumeWindowShown), ctx);
}

void MenuModel::repeat_hotkey(proto::KeyCode code, PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);
    if (keys_captured())
        return;
    UiEvent again{};
    again.raw = code;
    (void)hotkeys_.take(again, ctx);
}

void MenuModel::raise_usb_wait_(PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);
    if (usb_wait_spent_ || !ctx.sys.storage_sd_fallback || hd_open_owed_)
        return;
    usb_wait_spent_ = true;
    if (binding_.front_end() && !rescue_open())
        raise_overlay(make_usb_wait_page(), ctx);
}

}
