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
    stack_.push(make_unlock_page());
    forget_hd_window_(stack_.top_level());
    enter_top_(ctx);
    seed_navigator(ctx);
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
    return binding_.ui_capable() && ctx.audio && ctx.audio->pump.master_acted();
}

void MenuModel::raise_volume_window_(PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);
    if (!ctx.audio || !ctx.audio->pump.take_master_act())
        return;
    const auto top = stack_.top();
    if (menu_has_focus()
        || hd_open_owed_
        || stack_.key_owner() == PageKeys::Terminal
        || (top && top->facts().loading_bar))
        return;
    raise_overlay(
        make_text_info_page(volume_window_text(ctx.audio->pump), kVolumeWindowShown),
        ctx
    );
}

void MenuModel::post_notice(
    std::string_view text,
    cores::NoticeHold hold,
    proto::BindGeneration gen,
    cores::NoticeOver over
) {
    TASTY_SEAT_BODY(MenuModel);
    if (text.empty())
        return;

    if (notice_owed() && notice_->result && !gen.ahead_of(notice_->gen))
        return;
    notice_ = HeldNotice{.text = std::string{text}, .hold = hold, .gen = gen, .over = over};
}

void MenuModel::post_result(std::string_view text, proto::BindGeneration gen) {
    TASTY_SEAT_BODY(MenuModel);
    notice_ = HeldNotice{
        .text = std::string{text},
        .gen = gen,
        .over = cores::NoticeOver::Menu,
        .result = true
    };
}

bool MenuModel::keep_for_core_(
    app::InfoId id,
    proto::BindGeneration about,
    const PageContext& ctx
) {
    TASTY_SEAT_BODY(MenuModel);
    if (conf_gen().ahead_of(about))
        return false;
    const bool shown = binding_.ui_capable() && about == conf_gen();

    const bool slot_free = !notice_owed() || about.ahead_of(notice_->gen);
    if (slot_free && ctx.clock) {
        notice_ = HeldNotice{
            .gen = about,
            .raised = shown,
            .until = ctx.clock->now() + InfoWindows::kNoticeShown,
            .id = id,
            .early = binding_.departed()
        };
    } else if (!shown) {
        diagnostics_.refuse_info();
    }
    return shown;
}

void MenuModel::raise_core_notice_(PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);
    if (!notice_owed() || !ctx.clock)
        return;
    if (notice_->gen.ahead_of(conf_gen()))
        return;
    if (notice_->gen != conf_gen()) {
        notice_.reset();
        return;
    }
    const auto top = stack_.top();
    if (top && (top->facts().loading_bar || top->facts().holds_core_notice))
        return;
    const bool over_menu = notice_->over == cores::NoticeOver::Menu;

    const bool covered = hd_open_owed_ || stack_.key_owner() == PageKeys::Terminal;
    if (over_menu && covered)
        return;
    std::chrono::milliseconds shown = InfoWindows::kNoticeShown;
    switch (notice_->hold) {
        case cores::NoticeHold::Info:
            break;
        case cores::NoticeHold::Error:
            shown = kErrorNoticeShown;
            break;
        case cores::NoticeHold::Summary:
            shown = info_windows_.knobs().controller;
            break;
    }
    std::unique_ptr<Page> page = notice_->id != app::InfoId::None
        ? make_info_page(notice_->id)
        : make_text_info_page(notice_->text, shown);
    if (!page || covered || (menu_has_focus() && !over_menu)) {
        notice_.reset();
        return;
    }
    raise_overlay(std::move(page), ctx);
    notice_->raised = true;
    notice_->early = binding_.departed();
    notice_->until = ctx.clock->now() + shown;
}

void MenuModel::rearm_notice_(const PageContext& ctx) noexcept {
    TASTY_SEAT_BODY(MenuModel);
    if (!notice_ || !notice_->raised || !ctx.clock)
        return;

    if (notice_->gen == conf_gen() && (notice_->early || ctx.clock->now() < notice_->until))
        notice_->raised = false;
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
