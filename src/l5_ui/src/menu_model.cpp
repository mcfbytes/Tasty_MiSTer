// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_model.h"

#include "ui/connect_port.h"
#include "ui/controller_port.h"
#include "ui/missing_tool.h"
#include "ui/settings/settings_port.h"
#include "ui/core_port.h"
#include "ui/status_port.h"
#include "ui/misc_page.h"
#include "ui/osd_tree.h"
#include "ui/rescue_page.h"
#include <linux/input-event-codes.h>

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/event.h"
#include "app/fb_terminal_host.h"
#include "app/hd/hd_crumb.h"
#include "app/identity_latch.h"
#include "app/notice_echo.h"
#include "app/notice_list.h"
#include "app/notice.h"
#include "app/hd/page_description.h"
#include "app/hd/pause_badge.h"
#include "app/recents/played_history.h"
#include "app/recents/recent_games.h"
#include "app/xml_kind.h"
#include "app/ui_request_ring.h"
#include "infra/ascii.h"
#include "proto/item.h"
#include "proto/item_probe.h"
#include "proto/standard_item.h"
#include "proto/status_word.h"
#include "ui/bootcore_page.h"
#include "ui/browser_launch.h"
#include "ui/browser_page.h"
#include "ui/build_env.h"
#include "ui/confirm_launch.h"
#include "ui/bluetooth_plan.h"
#include "ui/bt_devices_plan.h"
#include "ui/bt_pair_plan.h"
#include "ui/country_pick_plan.h"
#include "ui/network_plan.h"
#include "ui/text_entry_launch.h"
#include "ui/wifi_advanced_plan.h"
#include "ui/wifi_networks_plan.h"
#include "ui/wifi_saved_plan.h"
#include "ui/text_entry_page.h"
#include "ui/confirm_page.h"
#include "ui/core_options_page.h"
#include "ui/cheats_page.h"
#include "ui/config_slots_page.h"
#include "ui/core_settings_page.h"
#include "ui/dips_page.h"
#include "ui/hd_about_plan.h"
#include "ui/hd_controllers_plan.h"
#include "ui/hd_core_about_plan.h"
#include "ui/hd_display_plan.h"
#include "ui/hd_home_plan.h"
#include "ui/game_title.h"
#include "ui/hd_label.h"
#include "ui/hd_list_page.h"
#include "ui/hd_media_plan.h"
#include "ui/hd_options_view.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_recent_games_plan.h"
#include "ui/hd_root_plan.h"
#include "ui/hd_settings_plan.h"
#include "ui/hd_slot_sheet_plan.h"
#include "ui/joymap_page.h"
#include "ui/option_item.h"
#include "ui/osd_renderer.h"
#include "ui/document_launch.h"
#include "ui/script_launch.h"
#include "ui/script_request.h"
#include "ui/front_end_background.h"
#include "ui/settings/find_entry.h"
#include "ui/fb_terminal_page.h"
#include "ui/script_run_page.h"
#include "ui/slot_pick_host.h"
#include "ui/progress_page.h"
#include "ui/indicator_page.h"
#include "ui/info_page.h"
#include "ui/mount_refusal_page.h"
#include "ui/system_page.h"
#include "ui/key_decoder.h"
#include "ui/page_context.h"
#include "ui/page_home.h"
#include "ui/ui_event.h"

namespace mister::ui {

bool MenuModel::global_hotkeys_allowed() const noexcept {
    if (stack_.key_owner() == PageKeys::Terminal)
        return false;
    const auto p = stack_.focus_top();
    return !p || p->facts().allows_global_hotkeys;
}

bool MenuModel::keys_captured() const noexcept {
    const auto p = stack_.focus_top();
    return p && p->facts().captures_keys;
}

bool MenuModel::classic_presses() const noexcept {
    const auto p = stack_.focus_top();
    if (!p || hd_tree())
        return false;
    const PageFacts f = p->facts();
    return !f.captures_keys && !f.takes_presses;
}

bool MenuModel::menu_present() const noexcept {
    const auto top = stack_.top();
    return top && top->facts().counts_as_menu_present;
}

bool MenuModel::allow_cfg_switch() const {
    const auto top = stack_.top();
    return top && top->facts().allows_cfg_switch;
}

void MenuModel::seed_navigator(PageContext& ctx) noexcept {
    const auto top = stack_.top();
    if (!top) {
        nav_.set_mask(MenuMask{});
        return;
    }
    nav_.set_mask(top->mask(lend_(ctx).view()));
    nav_.set_index(top->selection());
}

void MenuModel::follow_mask_(MenuMask mask, RowIndex selection) noexcept {
    if (mask == nav_.mask())
        return;
    nav_.set_mask(mask);
    nav_.set_index(selection);
}

void MenuModel::arm_auto_pop(const PageContext& ctx) noexcept {

    const PageStack& pages = stack_;
    deadlines_.arm(pages.top(), ctx.clock);
}

std::unique_ptr<Page> MenuModel::make_page(PageId id, const PageArg& arg, PageContext& ctx) {

    if ((id == PageId::HdMenu || id == PageId::HdRecentGames) && arg.fits(page_takes(id)))
        refresh_recent_(ctx);
    PageCall at = lend_(ctx);
    std::unique_ptr<Page> page = factory_.make_page(id, arg, at, build_parts_());

    if (page == nullptr)
        diagnostics_.refuse_root_arm();
    return page;
}

MenuParts MenuModel::parts_() noexcept {
    return MenuParts{
        .items = items_,
        .status = mirror_.status_words(),
        .options = mirror_.option_table(),
        .dips = mirror_.dip_table(),
        .config_slots = mirror_.config_slot_table(),
        .verbs = verbs_,
        .now_playing = now_playing_,
        .recent_games = recent_games_,
        .bootcore = bootcore_,
        .style = style_,
        .hd_focus = hd_focus_,
        .baseline = baseline_,
        .lock = lock_,
        .cheat_cursor = cheat_cursor_
    };
}

PageFactory::Parts MenuModel::build_parts_() const noexcept {
    const auto opener = stack_.top();
    return PageFactory::Parts{
        .mirror = mirror_,
        .binding = binding_,
        .identity = identity_,
        .cheats = cheats_,
        .hd_presence = hd_presence_,
        .hd_mask = hd_mask_,
        .hd_classic = hd_classic_,
        .tree = hd_tree() ? OsdTree::Hd : OsdTree::Classic,
        .opener_rows = opener ? opener->osd_height() : kFullOsdRows,
        .focused = stack_.focus_top(),
        .flat = flat_
    };
}

BuildEnv MenuModel::build_env_(proto::SubmenuNo page, PageContext& ctx) noexcept {
    return factory_.build_env(page, lend_(ctx).view(), build_parts_());
}

app::recents::RecentGames::Played MenuModel::played_record_(
    const app::RememberedStem& stem
) const noexcept {
    const NowPlaying::Played& p = now_playing_.last();

    return app::recents::RecentGames::Played{
        .core_name = binding_.front_end() ? std::string_view{} : stem.view(),
        .core_image = p.core_image.view(),
        .path = p.path.view(),
        .title = p.title.view(),
        .row = p.row
    };
}

void MenuModel::refresh_recent_(PageContext& ctx) {
    if (!ctx.recents)
        return;
    const app::RememberedStem stem = file_stem();
    recent_games_
        .refresh(ctx.files, *ctx.recents, played_record_(stem), ctx.clock, played_records_(ctx));
}

std::span<const app::recents::PlayedHistory::Record> MenuModel::played_records_(PageContext& ctx) {
    (void)ctx.played.load();
    return ctx.played.records();
}

void MenuModel::apply(const Transition& t, PageContext& ctx) {
    switch (t.kind()) {
        case Transition::Kind::Stay:
            return;
        case Transition::Kind::Push: {
            const Transition::Push& a = *t.as_push();
            auto p = make_page(a.page, a.arg, ctx);
            if (p == nullptr) {
                refuse_core_sub_page_(a, ctx);
                return;
            }
            stack_.push(static_cast<std::unique_ptr<Page>&&>(p));
            forget_hd_window_(stack_.top_level());
            enter_top_(ctx);
            break;
        }
        case Transition::Kind::Pop: {

            const StackDepth popped = stack_.top_level();
            note_core_page_();
            pop_top_(ctx);
            forget_hd_window_(popped);
            break;
        }
        case Transition::Kind::Replace: {
            const Transition::Replace& a = *t.as_replace();
            auto p = make_page(a.page, a.arg, ctx);
            if (p == nullptr)
                return;
            note_core_page_();
            swap_top_(std::move(p), ctx);
            forget_hd_window_(stack_.top_level());
            enter_top_(ctx);
            break;
        }
        case Transition::Kind::CloseAll:

            note_core_page_();
            close_pages_(ctx);
            drop_owed_hd_();
            break;
        case Transition::Kind::Leave:

            note_core_page_();
            if (hd_tree() && stack_.depth() > 1) {
                pop_top_(ctx);
            } else {
                close_pages_(ctx);
                drop_owed_hd_();
            }
            break;
        case Transition::Kind::CoreRoot:
            apply(Transition::replace(core_root_(ctx)), ctx);

            if (binding_.front_end() && stack_.top_id() == PageId::System) {
                select_top_(system_row_of(SystemItem::Help), ctx);
            }
            return;
        case Transition::Kind::kCount:
            return;
    }
    note_core_page_();
    seed_navigator(ctx);
    arm_auto_pop(ctx);
    repaint_ = true;
}

void MenuModel::enter_top_(PageContext& ctx) {
    PageCall at = lend_(ctx);
    if (auto top = stack_.top())
        top->on_enter(at);
}

void MenuModel::select_top_(RowIndex row, PageContext& ctx) {
    PageCall at = lend_(ctx);
    if (auto top = stack_.top())
        top->set_selection(row, at);
    seed_navigator(ctx);
}

void MenuModel::retire_(std::unique_ptr<Page> page, PageContext& ctx) noexcept {
    if (!page)
        return;
    PageCall at = lend_(ctx);
    page->on_exit(at);
}

void MenuModel::close_pages_(PageContext& ctx) noexcept {
    PageCall at = lend_(ctx);
    for (const std::unique_ptr<Page>& page : stack_.clear())
        page->on_exit(at);
}

void MenuModel::swap_top_(std::unique_ptr<Page> next, PageContext& ctx) {
    retire_(stack_.pop(), ctx);
    stack_.push(std::move(next));
}

void MenuModel::pop_top_(PageContext& ctx) {
    retire_(stack_.pop(), ctx);
    PageCall at = lend_(ctx);
    if (auto top = stack_.top())
        top->on_facts(at);
}

void MenuModel::note_core_page_() {
    if (!hd_tree())
        resume_.note(stack_);
}

void MenuModel::reopen_core_page_(PageContext& ctx) {
    const std::optional<CoreResume::Spot> spot = resume_.under(stack_.top_id());
    if (!spot)
        return;
    apply(Transition::push(spot->sub.page, PageArg{spot->sub.submenu}), ctx);
    const auto root = stack_.beneath();
    const auto sub = stack_.top();
    if (!root || !sub) {
        resume_.forget();
        return;
    }
    PageCall at = lend_(ctx);
    if (const auto core = root->core_page())
        core->take_up(spot->root, at);
    if (const auto core = sub->core_page())
        core->take_up(CorePlace{.owes_reset = spot->sub.owes_reset}, at);
}

void MenuModel::refuse_core_sub_page_(const Transition::Push& refused, PageContext& ctx) {
    const auto top = stack_.top();
    if (hd_tree() || !top || !top->core_page() || refused.page != top->id())
        return;
    select_top_(RowIndex{}, ctx);
    repaint_ = true;
}

bool MenuModel::empty_core_page_on_top_(PageContext& ctx) {
    const auto top = stack_.top();
    const auto core = top ? top->core_page() : infra::OptRef<ICorePage>{};
    return core && core->empty(lend_(ctx).view());
}

void MenuModel::leave_empty_core_page_(PageContext& ctx) {
    if (hd_tree())
        return;
    while (empty_core_page_on_top_(ctx) && stack_.depth() > 1) {
        apply(Transition::pop(), ctx);
        select_top_(RowIndex{}, ctx);
    }
    if (empty_core_page_on_top_(ctx))
        apply(Transition::replace(PageId::System), ctx);
}

bool MenuModel::hd_tree() const noexcept {
    if (tree_of(stack_.bottom_id()) == OsdTree::Hd)
        return true;
    const auto top = stack_.top();
    return hd_presence_.is_present() && stack_.depth() == 1 && top && top->facts().loading_bar;
}

bool MenuModel::hd_open_waits_() const noexcept {
    const app::hd::HdPresence::Kind k = hd_presence_.kind();
    return k == app::hd::HdPresence::Kind::Pending || k == app::hd::HdPresence::Kind::Faulted;
}

void MenuModel::follow_hd_presence(app::hd::HdPresence presence, PageContext& ctx) {
    hd_presence_ = presence;
    if (hd_open_owed_) {

        if (!presence.is_present() && !presence.is_absent())
            return;
        sync_cells(ctx);
        stamp_session(ctx);
        const bool still_owed = hd_open_owed_.has_value();
        hd_open_owed_.reset();
        if (still_owed)
            open_owed_root_(ctx);
        return;
    }

    if (hd_awaits_sink_ && presence.is_present() && *hd_awaits_sink_ == root_shape_()) {
        drop_owed_hd_();
        replace_root_(ctx);
        return;
    }
    if (!hd_open_ends_(presence))
        return;

    if (binding_.front_end() && presence.classic_stands_in()) {
        replace_root_(ctx);
        return;
    }
    apply(Transition::close_all(), ctx);
}

void MenuModel::drop_owed_hd_() noexcept {
    hd_open_owed_.reset();
    hd_awaits_sink_.reset();
}

MenuModel::RootShape MenuModel::root_shape_() const noexcept {
    return {.pages = stack_.open_pages(), .top = stack_.top_id()};
}

void MenuModel::open_owed_root_(PageContext& ctx) {
    if (menu_up())
        return;
    replace_root_(ctx);
    return_console_(ctx);
}

void MenuModel::return_console_(PageContext& ctx) {
    if (!front_end_live() || stack_.empty() || !ctx.session.console_view)
        return;
    if (launcher_hosting())
        return;
    if (!ctx.terminal || !ctx.terminal->left_running())
        return;
    apply(Transition::push(PageId::FbTerminal), ctx);
}

bool MenuModel::leave_console_(const UiEvent& ev, PageContext& ctx) {
    const auto top = stack_.top();
    if (!top || top->facts().keys != PageKeys::Terminal)
        return false;
    PageCall at = lend_(ctx);
    const Transition t = top->handle(ev, at);
    if (t.kind() == Transition::Kind::Stay)
        return false;
    apply(t, ctx);
    return true;
}

void MenuModel::open_menu(PageContext& ctx) {
    if (stack_.empty())
        open_root(ctx);
    else
        open_owed_root_(ctx);
}

void MenuModel::replace_root_(PageContext& ctx) {
    const auto top = stack_.top();
    if (top)
        show_latch_.mark_closed();
    const bool popup = top && top->facts().overlay_slot && !top->facts().loading_bar;
    std::unique_ptr<Page> kept = popup ? stack_.take_top() : nullptr;
    const auto under = stack_.top();
    std::unique_ptr<Page> counts = under && under->facts().outlives_root ? stack_.take_top()
                                                                         : nullptr;
    close_pages_(ctx);
    stamp_session(ctx);
    open_root(ctx);
    if (counts) {
        stack_.push(std::move(counts));
        seed_navigator(ctx);
        arm_auto_pop(ctx);
    }
    if (kept)
        raise_overlay(std::move(kept), ctx);
}

bool MenuModel::hd_open_ends_(app::hd::HdPresence presence) const noexcept {
    if (!presence.is_absent() || stack_.bottom_id() != PageId::HdMenu)
        return false;
    if (stack_.any_runs_a_process())
        return false;
    return presence.absence() != app::hd::HdAbsence::Tenant || !stack_.holds(PageId::FbTerminal);
}

void MenuModel::open_choice_list_(PageContext& ctx) {
    const bool hd = hd_presence_.is_present();
    if (binding_.front_end() || (!hd && !hd_presence_.is_absent()))
        return;
    if (stack_.empty())
        open_root(ctx);
    if (stack_.empty() || hd_tree() != hd)
        return;
    apply(Transition::push(hd ? PageId::HdChoiceList : PageId::ChoiceList), ctx);
    if (const app::LoadChoiceAsk* asked = ctx.core.choice())
        ctx.core.opened(asked->asked);
}

bool MenuModel::describe_top(app::hd::PageDescription& out, PageContext& ctx) {
    const auto top = stack_.top();
    if (!top)
        return false;
    const StackDepth level = stack_.top_level();

    const PageCall at = lend_(ctx);
    const auto window = hd_window_first_.find(level);
    out.first = window ? *window : RowIndex{};
    if (!top->describe(out, at.view()))
        return false;
    if (window)
        *window = out.first;

    if (level.above_bottom()) {
        out.hub = {};
        app::hd::PageDescription::Hub nearest{};
        const std::size_t total = stack_.depth();
        std::size_t index = 0;
        stack_.for_each_live([&](const Page& page) {
            const std::size_t above = total - 1 - index;
            ++index;
            if (above == 0)
                return;
            const app::hd::PageDescription::Hub kept = out.hub;
            if (page.describe_hub(out, at.view())) {
                nearest = out.hub;
                nearest.depth = app::hd::HubDepth{StackDepth::truncating(above).hub_depth()};
            }
            out.hub = kept;
        });
        out.hub = nearest;
    }
    out.crumb = app::hd::hd_crumb(items_.core_name(), out.title.view());
    if (now_playing_.game_loaded()) {
        (void)out.subtitle.assign(now_playing_.title());
    } else if (!binding_.front_end()) {
        (void)out.subtitle.assign(
            now_playing_.idle_line(items_, build_env_(proto::kRootSubmenu, ctx))
        );
    }
    return true;
}

void MenuModel::on_request_done(
    proto::CorrelationTag tag,
    std::int64_t unix_time,
    PageContext& ctx
) {
    const infra::OptRef<app::UiRequestRing> asks = ctx.ui_requests;
    const std::optional<app::SessionIdentity> cid = identity_.copy();
    const std::span<const cores::FileSlot> slots = cid ? cid->slots
                                                       : std::span<const cores::FileSlot>{};
    const bool recorded = now_playing_
                              .on_done(asks ? asks->pending(tag) : std::nullopt, slots, unix_time);
    if (asks)
        asks->forget(tag);
    const app::RememberedStem stem = file_stem();
    const app::recents::RecentGames::Played p = played_record_(stem);

    if (recorded && p.row) {
        std::string image{p.core_image};

        if (image.empty())
            image = app::recents::RecentGames::core_image_of(ctx.files, p.core_name);
        (void)ctx.played.record(
            app::recents::PlayedHistory::Record{
                .core_image = std::move(image),
                .core_name = std::string{p.core_name},
                .path = std::string{p.path},
                .title = std::string{p.title},
                .row = *p.row,
                .unix_time = unix_time,
            }
        );
    }

    if (recent_games_.built() && ctx.recents.has_value()) {
        recent_games_
            .update(ctx.files, *ctx.recents, played_record_(stem), ctx.clock, played_records_(ctx));
    }
}

void MenuModel::on_request_refused(proto::CorrelationTag tag, PageContext& ctx) {
    if (ctx.ui_requests)
        ctx.ui_requests->forget(tag);
}

void MenuModel::on_core_load_done(
    proto::CorrelationTag tag,
    std::chrono::sys_seconds at,
    PageContext& ctx
) {
    const infra::OptRef<app::UiRequestRing> asks = ctx.ui_requests;
    const infra::OptRef<const app::UiRequestRing::Pending> ask = asks
        ? asks->pending(tag)
        : infra::OptRef<const app::UiRequestRing::Pending>{};
    now_playing_.on_core_loaded(ask);

    if (ask && app::xml_kind_of(ask->path.view()) == app::XmlKind::Mra && !ask->row) {
        (void)ctx.played.record(
            app::recents::PlayedHistory::Record{
                .core_image = std::string{ask->path.view()},
                .core_name = std::string{app::recents::kManifestCore},
                .path = std::string{ask->path.view()},
                .title = game_title(ask->path.view()),
                .row = proto::FileRowId::file(proto::IoIndex{}),
                .unix_time = at.time_since_epoch().count(),
            }
        );
    }

    if (recent_games_.built()) {
        const app::RememberedStem stem = file_stem();
        recent_games_.relist(ctx.files, played_record_(stem), ctx.clock, played_records_(ctx));
    }
    if (asks)
        asks->forget_through(tag);
}

void MenuModel::on_core_load_failed(proto::CorrelationTag tag, PageContext& ctx) {
    if (ctx.ui_requests)
        ctx.ui_requests->forget_through(tag);
}

void MenuModel::forget_hd_window_(StackDepth level) noexcept {
    if (auto window = hd_window_first_.find(level))
        *window = RowIndex{};
}

bool MenuModel::show_progress(PageContext& ctx, cores::Progress progress) {
    const auto top = stack_.top();
    const auto view = top ? top->progress_view() : infra::OptRef<IProgressView>{};
    if (progress.total == 0) {
        transfers_.clear();
        if (!view)
            return false;
        pop_top_(ctx);
        seed_navigator(ctx);

        arm_auto_pop(ctx);
        invalidate_surface();
        repaint_ = true;
        return true;
    }
    transfers_.begin(ctx);
    if (view) {
        view->set_progress(progress);

        arm_auto_pop(ctx);
        repaint_ = true;
        return true;
    }

    if (menu_has_focus()) {
        diagnostics_.count_progress_masked();
        return false;
    }
    auto p = make_progress_page(transfers_.name());
    if (p == nullptr)
        return false;
    if (auto v = p->progress_view())
        v->set_progress(progress);
    place_overlay(std::move(p), ctx);
    enter_top_(ctx);
    seed_navigator(ctx);
    arm_auto_pop(ctx);
    repaint_ = true;
    return true;
}

void MenuModel::place_overlay(std::unique_ptr<Page> p, PageContext& ctx) {
    const auto top = stack_.top();

    if (top && top->facts().overlay_slot) {
        swap_top_(std::move(p), ctx);
    } else {
        stack_.push(static_cast<std::unique_ptr<Page>&&>(p));
    }
    forget_hd_window_(stack_.top_level());
}

bool MenuModel::drain_notices(PageContext& ctx) {
    if (!ctx.notices)
        return false;
    const app::NoticeList::Batch batch = ctx.notices->take();
    for (const app::Notice& notice : batch) {
        if (notice.progress) {
            on_progress(*notice.progress, ctx);
        } else {
            on_info(notice.id, ctx);
            if (ctx.notice_echo)
                ctx.notice_echo->notice_info(notice.id);
        }
    }
    return !batch.empty();
}

bool MenuModel::open_indicators(PageContext& ctx) {
    if (!ctx.indicators || !stack_.empty() || !binding_.ui_capable())
        return false;
    stack_.push(make_indicator_page());
    enter_top_(ctx);
    seed_navigator(ctx);
    arm_auto_pop(ctx);
    repaint_ = true;
    return true;
}

bool MenuModel::close_indicators(PageContext& ctx) {
    const auto top = stack_.top();
    if (!top || !top->facts().indicator_board)
        return false;
    pop_top_(ctx);
    seed_navigator(ctx);
    arm_auto_pop(ctx);
    repaint_ = true;
    return true;
}

bool MenuModel::push_info(PageContext& ctx, app::InfoId id) {
    auto p = make_info_page(id);
    if (p == nullptr)
        return false;
    raise_overlay(static_cast<std::unique_ptr<Page>&&>(p), ctx);
    return true;
}

void MenuModel::raise_overlay(std::unique_ptr<Page> p, PageContext& ctx) {
    place_overlay(std::move(p), ctx);
    enter_top_(ctx);
    seed_navigator(ctx);

    arm_auto_pop(ctx);
    repaint_ = true;
}

void MenuModel::raise_bootcore_(PageContext& ctx) {
    if (bootcore_.tick(ctx))
        bootcore_window_owed_ = true;
    if (!bootcore_window_owed_ || hd_open_owed_)
        return;
    bootcore_window_owed_ = false;
    if (bootcore_.armed())
        raise_overlay(make_bootcore_page(lend_(ctx).view()), ctx);
}

MenuModel::KeyPhase MenuModel::pump_key_(PageContext& ctx) {
    KeyPhase out{};

    std::optional<UiEvent> ev;
    if (ctx.keys) {
        const auto rt = stack_.top();
        ctx.keys->set_repeat_all(rt && rt->facts().repeat_all_keys);
        ctx.keys->set_repeat_steps(hd_tree());

        ctx.keys->set_menu_on_press(classic_presses() && !rescue_open());
        ev = ctx.keys->pop();
    }
    if (!ev.has_value())
        return out;

    const bool captured = keys_captured();
    if (!captured && hotkeys_.take(*ev, ctx)) {
        out.did = true;
        out.round_over = true;
        return out;
    }
    menu_key_read_ = true;
    hd_awaits_sink_.reset();

    if (KeyDecoder::is_make(ev->raw, svc::EvdevCode{KEY_F2})
        && ev->repeat_depth == 1
        && classic_presses())
        ctx.menu.hide_datecode = !ctx.menu.hide_datecode;

    if (bootcore_.on_key(ev->raw)) {
        diagnostics_.count_bootcore_cancel();
        out.did = tick_top_(ctx);
    }
    if (bootcore_.claims(ev->raw) && hd_tree()) {
        out.did = true;
        return out;
    }

    const UiButtonMask buttons = ev->buttons;

    if (buttons != UiButtonMask{} && (menu_has_focus() || !buttons.intersects({UiEvent::Menu})))
        hd_open_owed_.reset();

    constexpr std::uint16_t kRearm = UiEvent::Menu
        | UiEvent::Select
        | UiEvent::Up
        | UiEvent::Down
        | UiEvent::Left
        | UiEvent::Right
        | UiEvent::Plus
        | UiEvent::Minus;
    if (buttons.intersects({kRearm})) {
        diagnostics_.count_help_rearm();
        if (ctx.clock) {
            deadlines_.rearm_help(ctx.clock->now());
        }
    }

    if (!menu_has_focus()) {
        if (buttons.intersects({UiEvent::Menu}) && leave_console_(*ev, ctx)) {
            out.did = true;
            out.round_over = true;
            return out;
        }

        if (buttons.intersects({UiEvent::Menu}) && stack_.key_owner() != PageKeys::Terminal) {
            if (osd_open()) {

                close_pages_(ctx);
                seed_navigator(ctx);
                arm_auto_pop(ctx);
                show_latch_.mark_closed();
                diagnostics_.count_overlay_trade();
            }
            if (ctx.clock && lock_.locked(ctx.clock->now()))
                open_unlock_(ctx);
            else
                open_chord_root_(ctx, *ev);
            out.did = true;
        }
        out.round_over = true;
        return out;
    }

    if (buttons.intersects({UiEvent::Menu})
        && binding_.front_end()
        && hd_presence_.is_present()
        && stack_.depth() == 1u
        && stack_.top_id() == PageId::System) {
        show_latch_.mark_closed();
        close_pages_(ctx);
        stamp_session(ctx);
        open_chord_root_(ctx, *ev);
        out.did = true;
        out.round_over = true;
        return out;
    }

    bool routed = false;
    if (captured) {

    } else if (KeyDecoder::is_make(ev->raw, svc::EvdevCode{KEY_F11})) {
        routed = true;
        const auto run = stack_.top();
        const bool mid_script = run && run->holds_live_script();
        if (mid_script) {
            diagnostics_.refuse_bt();
        } else {
            open_bt_pairing(ctx);
            out.did = true;
        }
    } else if (KeyDecoder::is_make(ev->raw, svc::EvdevCode{KEY_F7})) {

        routed = open_define_buttons(ctx);
        if (routed)
            out.did = true;
    } else if (KeyDecoder::is_make(ev->raw, svc::EvdevCode{KEY_F10})) {

        routed = open_gun_calibration(ctx);
        if (routed)
            out.did = true;
    } else if (KeyDecoder::is_make(ev->raw, svc::EvdevCode{KEY_F1})) {

        routed = open_background_sheet(ctx);
        if (routed)
            out.did = true;
    } else if (KeyDecoder::is_make(ev->raw, svc::EvdevCode{KEY_F9})) {
        routed = open_linux_console(ctx);
        if (routed)
            out.did = true;
    } else if (open_find_(ctx, *ev)) {
        routed = true;
        out.did = true;
    }

    auto top = stack_.top();
    if (routed)
        top = std::nullopt;

    PageCall at = lend_(ctx);
    const HdKeyRemap::Axis axis = top && hd_tree() ? remap_.axis(*top, style_, buttons, at.view())
                                                   : HdKeyRemap::Axis{};
    const bool across = axis.move != HdKeyRemap::Axis::Move::None;
    if (top) {
        bool moved = false;
        if (across) {
            moved = remap_.apply(axis, nav_);
        } else if (buttons.intersects({UiEvent::Up})) {
            moved = nav_.move(Navigator::Direction::Up);
        } else if (buttons.intersects({UiEvent::Down})) {
            moved = nav_.move(Navigator::Direction::Down);
        }
        if (moved) {
            top->set_selection(nav_.index(), at);
            repaint_ = true;
        }
    }

    if (top) {
        UiEvent forwarded = *ev;
        constexpr std::uint16_t kSides = UiEvent::Left | UiEvent::Right;
        forwarded.buttons = across ? buttons.without({kSides}) : buttons;

        const HdKeyRemap::Refresh rw = hd_tree() ? remap_.refresh(*top, forwarded, at.view())
                                                 : HdKeyRemap::Refresh{forwarded, false};
        Transition t = route_answer_(top->handle(rw.ev, at), ctx);
        follow_mask_(top->mask(at.view()), top->selection());

        if (top->selection() != nav_.index())
            nav_.set_index(top->selection());
        if (rw.one_page) {
            const HdKeyRemap::Settled s = HdKeyRemap::settle(t, stack_.depth());
            if (s.dropped)
                disarm_launches_(ctx);
            t = s.t;
        }
        apply(t, ctx);

        (void)drain_notices(ctx);

        repaint_ = true;
        out.did = true;
    }
    return out;
}

Transition MenuModel::route_answer_(Transition own, PageContext& ctx) {
    const auto top = stack_.top();
    if (!top)
        return own;
    const std::optional<PopupAnswer> answer = top->take_answer();
    if (!answer)
        return own;
    PageCall at = lend_(ctx);
    std::optional<Transition> said;
    stack_.for_each_live([&](Page& page) {
        if (!said)
            said = page.on_answer(*answer, at);
    });

    if (!said)
        said = cores_.answer(*answer, at);
    if (!said && ctx.find)
        said = ctx.find->answer(*answer, at);
    const Transition t = said ? *said : unclaimed(*answer);
    top->on_answered(t);
    return t;
}

bool MenuModel::tick_top_(PageContext& ctx) {
    const auto top = stack_.top();
    if (!top)
        return false;
    PageCall at = lend_(ctx);
    const Transition t = route_answer_(top->on_tick(at), ctx);
    if (t.kind() != Transition::Kind::Stay) {
        apply(t, ctx);
        (void)drain_notices(ctx);
        return true;
    }
    follow_mask_(top->mask(at.view()), top->selection());

    if (top->facts().wake_every_round)
        repaint_ = true;
    (void)drain_notices(ctx);
    return false;
}

bool MenuModel::pump(PageContext& ctx, OsdRenderer& out) {
    diagnostics_.count_pump();

    sync_cells(ctx);
    stamp_session(ctx);

    {
        const ConnectDemand wanted = stack_.connect_demand();
        if (ctx.connect.pump(wanted) && wanted != ConnectDemand{})
            repaint_ = true;
    }

    if (std::exchange(status_moved_, false))
        repaint_ = true;
    if (ctx.status_port) {
        const app::StatusDemand wanted = stack_.status_demand();
        if (ctx.status_port->pump(wanted) && wanted != app::StatusDemand{})
            status_moved_ = true;
    }

    if (ctx.core.pump())
        repaint_ = true;

    if (ctx.settings) {
        if (!osd_open())
            (void)ctx.settings->flush();
        if (mirror_.conf_gen() != settings_gen_) {
            settings_gen_ = mirror_.conf_gen();
            ctx.settings->core_loaded();
        }
    }

    bool cleared_this_round = false;
    if (invalidate_) {
        invalidate_ = false;
        diagnostics_.count_invalidation();
        out.clear();
        repaint_ = true;
        cleared_this_round = true;
    }

    if (!binding_.ui_capable())
        return false;

    raise_usb_wait_(ctx);

    if (ctx.core.choice_unopened())
        open_choice_list_(ctx);

    leave_empty_core_page_(ctx);

    if (auto top = stack_.top()) {
        PageCall at = lend_(ctx);
        top->on_facts(at);

        follow_mask_(top->mask(at.view()), top->selection());

        out.set_visible_rows(
            binding_.front_end() ? proto::OsdSurface::kMaxRows : osd_rows_of(top->osd_height())
        );
    }

    bool did = tick_top_(ctx);

    if (ctx.clock && deadlines_.fired(ctx.clock->now())) {
        deadlines_.consume_pop();
        if (!stack_.empty()) {
            pop_top_(ctx);
            seed_navigator(ctx);
            arm_auto_pop(ctx);
            repaint_ = true;
            did = true;
        }
    }

    raise_bootcore_(ctx);
    raise_info_windows_(ctx);
    raise_volume_window_(ctx);
    raise_core_notice_(ctx);

    const KeyPhase key = pump_key_(ctx);
    did = did || key.did;

    if (ctx.settings
        && ctx.settings->take_unsent_notice()
        && push_info(ctx, app::InfoId::SettingsUnsent))
        did = true;
    if (key.round_over)
        return did;

    leave_empty_core_page_(ctx);

    if (show_latch_.on_open(osd_open())) {

        if (!cleared_this_round) {
            diagnostics_.count_invalidation();
            out.clear();
            repaint_ = true;
        }
    }

    if (repaint_) {
        repaint_ = false;
        if (auto top = stack_.top()) {
            out.set_height(top->osd_height());

            out.set_stripe(
                top->facts().has_title_strip ? OsdRenderer::Stripe::Title
                                             : OsdRenderer::Stripe::Window
            );
            const PageCall at = lend_(ctx);
            top->render(out, at.view());

            proto::InfoWindow window = top->info_window(at.view()).value_or(proto::InfoWindow{});
            if (!window.empty()) {
                window = app::placed(
                    window,
                    top->info_anchor(at.view()),
                    ctx.session.info_origin,
                    ctx.session.info_plane
                );
            }
            out.publish_info_window(window);
            did = true;
        }
    }

    if (binding_.front_end() && ctx.clock) {
        if (deadlines_.take_status_tick(ctx.clock->now())) {

            ctx.status.sdram_cfg = ctx.session.sdram_cfg;
            out.composite_status_bar(ctx.status);
            did = true;
        }
    }
    return did;
}

void MenuModel::on_core_loaded(proto::CoreType type, bool front_end, PageContext& ctx) {

    sync_cells(ctx);
    set_core_type(type);

    set_front_end(front_end);
    binding_.arrive();
    latch_browse_home();
    stamp_session(ctx);

    close_pages_(ctx);
    rearm_notice_(ctx);
    resume_.forget();
    bootcore_.on_core_loaded(front_end);
    drop_owed_hd_();
    hd_focus_.clear();
    baseline_.clear();
    seed_navigator(ctx);
    arm_auto_pop(ctx);
    invalidate_surface();

    const bool rescue_reload = ctx.settings && ctx.settings->rescue().take_reload();
    if (rescue_reload && binding_.ui_capable()) {
        raise_rescue(ctx);
        return;
    }
    const bool hosted = launcher_cell_.sample().value.hosting;
    if (binding_.ui_capable() && binding_.front_end() && !hosted) {
        open_root(ctx);
        return_console_(ctx);
    }
}

void MenuModel::rebuild_masked_(Page& page, const PageFactory::Parts& parts, PageCall& at) {
    const auto target = page.mask_rebuild();
    if (!target)
        return;
    target->rebuild(at.menu.items, factory_.build_env(target->page(), at.view(), parts), at);
}

void MenuModel::on_hd_mask(proto::OsdMask m, bool front_end, PageContext& ctx) {

    sync_cells(ctx);

    sdram_latch_.on_mask(m, front_end, ctx.ui_requests);

    if (!(m == hd_mask_)) {
        hd_mask_ = m;

        PageCall at = lend_(ctx);
        const PageFactory::Parts parts = build_parts_();
        stack_.for_each_live([&](Page& page) { rebuild_masked_(page, parts, at); });
        seed_navigator(ctx);
        repaint_ = true;
    }
}

void MenuModel::on_info(app::InfoId id, PageContext& ctx, proto::BindGeneration about) {

    sync_cells(ctx);
    if (id == app::InfoId::SaveWritten)
        baseline_.rebase(items_, mirror_.status_words());
    if (!about.is_unminted() && !keep_for_core_(id, about, ctx))
        return;

    if (!binding_.ui_capable()) {
        diagnostics_.refuse_info();
        return;
    }

    if (push_info(ctx, id) && info_holds_core_notice(id))
        rearm_notice_(ctx);
}

void MenuModel::on_mount_refused(svc::MountRefusal reason, PageContext& ctx) {

    sync_cells(ctx);
    if (!binding_.ui_capable()) {
        diagnostics_.refuse_info();
        return;
    }
    raise_overlay(make_mount_refusal_page(reason), ctx);
}

void MenuModel::on_forecast(app::LoadEstimate estimate, proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(MenuModel);
    diagnostics_.heard_forecast(estimate, tag);
}

void MenuModel::on_progress(cores::Progress progress, PageContext& ctx) {
    diagnostics_.heard_progress(progress);

    sync_cells(ctx);

    if (!binding_.ui_capable()) {
        diagnostics_.refuse_progress();
        return;
    }
    (void)show_progress(ctx, progress);
}

void MenuModel::latch_browse_home() noexcept {
    binding_.latch_home(identity_);
}

app::hd::HdOsdStatus::Badge MenuModel::pause_badge() const noexcept {
    std::optional<proto::ItemProbe> probe;
    proto::Visibility row{};
    if (pause_row_) {
        probe = pause_row_->probe;
        row = pause_row_->visibility(items_, hd_mask_);
    }
    return app::hd::pause_badge(
        probe,
        binding_.pause_rule(),
        mirror_.status_words().status,
        row,
        osd_show() == proto::LinkOp::OsdShow::Menu
    );
}

std::string_view MenuModel::browse_home() const noexcept {
    return binding_.browse_home(items_.core_name());
}

app::RememberedStem MenuModel::file_stem() const noexcept {
    return binding_.file_stem(items_.core_name());
}

void MenuModel::stamp_session(PageContext& ctx) const noexcept {
    ctx.session.core_loaded = binding_.ui_capable() && !binding_.front_end();
    ctx.session.front_end = binding_.front_end();
    ctx.session.departed = binding_.departed();

    const std::string_view name = binding_.front_end() ? std::string_view{} : browse_home();
    (void)ctx.session.core_dir.assign(name);

    ctx.session.tree = hd_tree() ? OsdTree::Hd : OsdTree::Classic;
    ctx.session.sdram_cfg = sdram_cfg();
    ctx.session.conf_gen = mirror_.conf_gen();
}

bool MenuModel::cells_pending() const noexcept {
    return mirror_.pending();
}

bool MenuModel::connect_pending(const PageContext& ctx) const noexcept {
    return ctx.connect.pending(stack_.connect_demand());
}

bool MenuModel::status_pending(const PageContext& ctx) const noexcept {
    return status_moved_ || (ctx.status_port && ctx.status_port->pending()) || ctx.core.pending();
}

bool MenuModel::settings_pending(
    const PageContext& ctx,
    os::RawMonotonicClock::time_point now
) const noexcept {
    if (!ctx.settings)
        return false;
    return ctx.settings->pending(now) || (!osd_open() && ctx.settings->queued());
}

void MenuModel::on_setting_written(
    const app::Event::SettingWritten& done,
    proto::CorrelationTag tag,
    PageContext& ctx
) {
    if (!ctx.settings)
        return;
    ctx.settings->on(done, tag);
    if (osd_open())
        repaint_ = true;
}

void MenuModel::on_host_edited(
    const app::Event::HostEdited& done,
    proto::CorrelationTag tag,
    PageContext& ctx
) {
    if (!ctx.status_port)
        return;
    ctx.status_port->on(done, tag);
    if (osd_open())
        repaint_ = true;
}

void MenuModel::on_trial_answered(
    const app::Event::TrialAnswered& done,
    proto::CorrelationTag tag,
    PageContext& ctx
) {
    if (!ctx.settings)
        return;
    ctx.settings->on(done, tag);
    if (osd_open())
        repaint_ = true;
}

void MenuModel::on_rescue_answered(
    const app::Event::RescueAnswered& done,
    proto::CorrelationTag tag,
    PageContext& ctx
) {
    if (!ctx.settings)
        return;
    ctx.settings->on(done, tag);
    if (osd_open())
        repaint_ = true;
}

void MenuModel::sync_cells(PageContext& ctx) {
    CoreCellMirror::Changed c = mirror_.sync();
    if (c.table)
        set_item_table(static_cast<proto::ItemTable&&>(*c.table), ctx);
    if (c.repaint)
        repaint_ = true;
}

void MenuModel::drop_pages_(PageContext& ctx) noexcept {
    note_core_page_();
    close_pages_(ctx);
    drop_owed_hd_();
    seed_navigator(ctx);
    deadlines_.disarm();
    repaint_ = true;
}

void MenuModel::disarm_launches_(PageContext& ctx) noexcept {
    if (ctx.launches.browser)
        ctx.launches.browser->disarm();
    if (ctx.launches.script)
        ctx.launches.script->disarm();
    if (ctx.launches.confirm)
        ctx.launches.confirm->disarm();
    if (ctx.launches.entry)
        ctx.launches.entry->disarm();
    if (ctx.launches.document)
        ctx.launches.document->disarm();
}

void MenuModel::close_osd(PageContext& ctx) noexcept {
    TASTY_SEAT_BODY(MenuModel);
    if (stack_.any_runs_a_process()) {
        diagnostics_.refuse_close();
        return;
    }
    drop_pages_(ctx);
}

void MenuModel::close_for_fatal(PageContext& ctx) noexcept {
    TASTY_SEAT_BODY(MenuModel);
    disarm_launches_(ctx);
    drop_pages_(ctx);
}

void MenuModel::set_item_table(proto::ItemTable t, PageContext& ctx) {

    if (!(t == items_))
        baseline_.clear();
    items_ = std::move(t);

    hd_mask_ = proto::OsdMask{};
    pause_row_ = proto::place_standard_item(items_, proto::StandardItem::PauseOnOsd);
    verbs_ = declared_core_verbs(items_.core_name());
    drop_pages_(ctx);
    resume_.forget();
    invalidate_surface();
}

PageId MenuModel::core_root_(PageContext& ctx) {
    const PageCall at = lend_(ctx);
    const PageFactory::Parts parts = build_parts_();
    for (const RootRow& row : kRootArms) {
        if (row.arm != RootArm::HdMenu && factory_.root_arm_holds(row.arm, at.view(), parts))
            return row.page;
    }
    return PageId::System;
}

void MenuModel::open_root(PageContext& ctx) {
    if (!stack_.empty())
        return;
    if (!binding_.ui_capable())
        return;

    hd_classic_ = core_root_(ctx);

    if (hd_open_waits_()) {
        if (!hd_open_owed_)
            hd_open_owed_ = ctx.clock ? ctx.clock->now() : os::RawMonotonicClock::time_point{};
        return;
    }

    for (const RootRow& row : kRootArms) {
        if (!factory_.root_arm_holds(row.arm, lend_(ctx).view(), build_parts_())) {
            if (row.arm != RootArm::HdMenu)
                diagnostics_.refuse_root_arm();
            continue;
        }

        auto p = make_page(row.page, PageArg{}, ctx);
        if (p == nullptr)
            continue;
        if (row.arm == RootArm::System && binding_.front_end()) {

            PageCall at = lend_(ctx);
            p->set_selection(system_row_of(SystemItem::Exit), at);
        }
        stack_.push(static_cast<std::unique_ptr<Page>&&>(p));
        forget_hd_window_(stack_.top_level());
        enter_top_(ctx);
        reopen_core_page_(ctx);

        if (binding_.front_end() && row.page == PageId::System) {
            PageCall at = lend_(ctx);
            if (auto sys = stack_.top())
                apply(sys->open_root_child(at), ctx);
        }
        hd_awaits_sink_ = hd_presence_.awaits_display() ? std::optional{root_shape_()}
                                                        : std::nullopt;
        seed_navigator(ctx);
        arm_auto_pop(ctx);
        repaint_ = true;

        if (ctx.terminal && ctx.terminal->view_missed())
            return_console_(ctx);
        return;
    }
}

void MenuModel::open_bt_pairing(PageContext& ctx) {

    if (stack_.any_bt_pairing()) {
        diagnostics_.refuse_bt();
        return;
    }
    const PageArg arg{PairStart::AutoFirst};
    apply(
        osd_open() ? Transition::replace(PageId::BtPair, arg)
                   : Transition::push(PageId::BtPair, arg),
        ctx
    );
}

PageId MenuModel::define_buttons_page(const PageContext& ctx) const noexcept {
    if (!hd_tree())
        return PageId::JoyMap;
    return ctx.controllers ? PageId::HdDefineWizard : PageId::None;
}

bool MenuModel::open_define_buttons(PageContext& ctx) {
    if (!global_hotkeys_allowed())
        return false;
    const PageId page = define_buttons_page(ctx);
    if (page == PageId::None || stack_.top_id() == page)
        return false;

    const PageArg arg = page == PageId::HdDefineWizard ? PageArg{svc::KeyHash{}} : PageArg{};
    apply(Transition::push(page, arg), ctx);
    return stack_.top_id() == page;
}

bool MenuModel::offer_user_hold(UserHold hold, PageContext& ctx) {
    TASTY_SEAT_BODY(MenuModel);
    auto page = stack_.focus_top();
    PageCall at = lend_(ctx);
    if (!page || !page->take_user_hold(hold, at))
        return false;
    repaint_ = true;
    return true;
}

bool MenuModel::open_gun_calibration(PageContext& ctx) {
    if (!global_hotkeys_allowed() || !ctx.controllers)
        return false;
    if (stack_.top_id() == PageId::LightGunCal)
        return false;

    if (!hd_tree() && !ctx.controllers->has_light_gun())
        return false;

    apply(Transition::push(PageId::LightGunCal, PageArg{svc::KeyHash{}}), ctx);
    return stack_.top_id() == PageId::LightGunCal;
}

bool MenuModel::open_background_sheet(PageContext& ctx) {
    if (!global_hotkeys_allowed() || !hd_tree() || !ctx.front_end_bg)
        return false;
    if (ctx.front_end_bg->offer(front_end_live()) != FrontEndBgOffer::Offered)
        return false;
    if (stack_.top_id() == PageId::HdBackgroundSheet)
        return false;
    apply(Transition::push(PageId::HdBackgroundSheet), ctx);
    return stack_.top_id() == PageId::HdBackgroundSheet;
}

bool MenuModel::open_linux_console(PageContext& ctx) {

    const bool calibrating = !hd_tree() && stack_.top_id() == PageId::LightGunCal;
    if (!calibrating && !global_hotkeys_allowed())
        return false;
    if (!ctx.session.console_view || !ctx.launches.script)
        return false;
    if (stack_.top_id() == PageId::FbTerminal)
        return false;
    if (!ctx.sys.tools.has(app::ImageTool::Agetty)) {
        if (stack_.top_id() == PageId::Confirm)
            return false;
        PageCall at = lend_(ctx);
        const std::optional<Transition> said = open_missing_tool_notice(at, app::ImageTool::Agetty);
        if (!said)
            return false;
        apply(*said, ctx);
        return stack_.top_id() == PageId::Confirm;
    }
    apply(
        ctx.launches.script->open(PageId::FbTerminal, ScriptRequest::linux_console(), calibrating),
        ctx
    );
    const bool opened = stack_.top_id() == PageId::FbTerminal;
    if (!opened)
        ctx.launches.script->disarm();
    return opened;
}

bool MenuModel::settings_on_top_() {
    if (stack_.key_owner() != PageKeys::Menu)
        return false;
    constexpr std::array kSettingsPages{
        PageId::HdSettings,
        PageId::HdSettingsGroup,
        PageId::HdDisplay,
        PageId::HdControllers,
        PageId::HdAbout
    };
    if (std::ranges::find(kSettingsPages, stack_.top_id()) == kSettingsPages.end())
        return false;
    bool holds_hub = false;
    stack_.for_each_live([&](const Page& page) {
        if (page.id() == PageId::HdSettings)
            holds_hub = true;
    });
    return holds_hub;
}

bool MenuModel::open_find_(PageContext& ctx, const UiEvent& ev) {
    if (!ctx.find || !settings_on_top_())
        return false;
    std::string typed;
    if (!ev.buttons.intersects({UiEvent::Find})) {
        const char key = browser_ascii_key(ev.raw);
        if (key == 0)
            return false;
        typed.push_back(infra::ascii_lower(key));
    }
    apply(ctx.find->open(ctx, typed), ctx);
    return true;
}

void MenuModel::open_chord_root_(PageContext& ctx, const UiEvent& ev) {
    const bool alt = ev.mods.intersects({UiEvent::Alt});
    const bool win = ev.mods.intersects({UiEvent::Win});

    if ((!alt && !win) || hd_open_waits_()) {
        open_root(ctx);
        return;
    }
    const bool hd = hd_presence_.is_present();
    if (alt) {

        if (!hd && binding_.front_end()) {
            open_root(ctx);
            return;
        }
        if (hd)
            open_root(ctx);
        if (binding_.ui_capable()) {
            PageCall at = lend_(ctx);
            apply(cores_.open(false, at), ctx);
        }
        return;
    }
    if (hd) {
        open_root(ctx);
        if (!stack_.empty())
            apply(Transition::push(PageId::HdSettings), ctx);
        return;
    }
    if (binding_.ui_capable())
        apply(Transition::push(PageId::System), ctx);
}

void MenuModel::raise_rescue(PageContext& ctx) {
    disarm_launches_(ctx);
    note_core_page_();
    bootcore_.cancel();
    close_pages_(ctx);
    drop_owed_hd_();
    stack_.push(make_rescue_page());
    forget_hd_window_(stack_.top_level());
    enter_top_(ctx);
    seed_navigator(ctx);
    arm_auto_pop(ctx);
    invalidate_surface();
    repaint_ = true;
}

}
