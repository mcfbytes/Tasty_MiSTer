// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_model.h"

#include "ui/connect_port.h"
#include "ui/controller_port.h"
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
#include "app/hd/hd_crumb.h"
#include "app/identity_latch.h"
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

namespace {

class MaskRebuildPass {
public:
    MaskRebuildPass(MenuModel& model, const proto::ItemTable& items) noexcept
        : model_(model),
          items_(items) {}

    void operator()(Page& page) {
        const auto target = page.mask_rebuild();
        if (!target)
            return;
        target->rebuild(items_, model_.build_env(target->page()));
    }

private:
    MenuModel& model_;
    const proto::ItemTable& items_;
};

}

void MenuModel::seed_navigator() noexcept {
    const auto top = stack_.top();
    if (!top) {
        nav_.set_mask(MenuMask{});
        return;
    }
    nav_.set_mask(top->mask());
    nav_.set_index(top->selection());
}

void MenuModel::follow_mask_(const Page& top) noexcept {
    if (top.mask() == nav_.mask())
        return;
    nav_.set_mask(top.mask());
    nav_.set_index(top.selection());
}

void MenuModel::arm_auto_pop(const PageContext& ctx) noexcept {

    const PageStack& pages = stack_;
    deadlines_.arm(pages.top(), ctx.clock);
}

std::unique_ptr<Page> MenuModel::make_page(PageId id, const PageArg& arg, PageContext& ctx) {

    if ((id == PageId::HdMenu || id == PageId::HdRecentGames) && arg.fits(page_takes(id)))
        refresh_recent_(ctx);
    return factory_.make_page(id, arg, ctx);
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
                refuse_core_sub_page_(a);
                return;
            }
            stack_.push(static_cast<std::unique_ptr<Page>&&>(p));
            forget_hd_window_(stack_.top_level());
            if (auto top = stack_.top())
                top->on_enter(ctx);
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
            stack_.replace(static_cast<std::unique_ptr<Page>&&>(p));
            forget_hd_window_(stack_.top_level());
            if (auto top = stack_.top())
                top->on_enter(ctx);
            break;
        }
        case Transition::Kind::CloseAll:

            note_core_page_();
            stack_.clear();
            drop_owed_hd_();
            break;
        case Transition::Kind::Leave:

            note_core_page_();
            if (hd_tree() && stack_.depth() > 1) {
                pop_top_(ctx);
            } else {
                stack_.clear();
                drop_owed_hd_();
            }
            break;
        case Transition::Kind::CoreRoot:
            apply(Transition::replace(core_root_()), ctx);

            if (binding_.front_end() && stack_.top_id() == PageId::System) {
                if (auto top = stack_.top())
                    top->set_selection(system_row_of(SystemItem::Help));
                seed_navigator();
            }
            return;
        case Transition::Kind::kCount:
            return;
    }
    note_core_page_();
    seed_navigator();
    arm_auto_pop(ctx);
    repaint_ = true;
}

void MenuModel::pop_top_(PageContext& ctx) {
    stack_.pop();
    if (auto top = stack_.top())
        top->on_facts(ctx.sys, ctx.session);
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
    if (const auto core = root->core_page())
        core->take_up(spot->root);
    if (const auto core = sub->core_page())
        core->take_up(CorePlace{.owes_reset = spot->sub.owes_reset});
}

void MenuModel::refuse_core_sub_page_(const Transition::Push& refused) {
    const auto top = stack_.top();
    if (hd_tree() || !top || !top->core_page() || refused.page != top->id())
        return;
    top->set_selection(RowIndex{});
    seed_navigator();
    repaint_ = true;
}

bool MenuModel::empty_core_page_on_top_() {
    const auto top = stack_.top();
    const auto core = top ? top->core_page() : infra::OptRef<ICorePage>{};
    return core && core->empty();
}

void MenuModel::leave_empty_core_page_(PageContext& ctx) {
    if (hd_tree())
        return;
    while (empty_core_page_on_top_() && stack_.depth() > 1) {
        apply(Transition::pop(), ctx);
        if (auto parent = stack_.top())
            parent->set_selection(RowIndex{});
        seed_navigator();
    }
    if (empty_core_page_on_top_())
        apply(Transition::replace(PageId::System), ctx);
}

bool MenuModel::hd_tree() const noexcept {
    return factory_.hd_tree();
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
        sync_cells();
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
    if (menu_has_focus() || stack_.key_owner() == PageKeys::Terminal)
        return;
    replace_root_(ctx);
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
    stack_.clear();
    stamp_session(ctx);
    open_root(ctx);
    if (counts) {
        stack_.push(std::move(counts));
        seed_navigator();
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

bool MenuModel::describe_top(app::hd::PageDescription& out) {
    const auto top = stack_.top();
    if (!top)
        return false;
    const StackDepth level = stack_.top_level();

    const auto window = hd_window_first_.find(level);
    out.first = window ? *window : RowIndex{};
    if (!top->describe(out))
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
            if (page.describe_hub(out)) {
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
        (void)out.subtitle.assign(now_playing_.idle_line(items_, build_env(proto::kRootSubmenu)));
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
        if (recent_games_.built() && ctx.recents.has_value()) {
            const app::RememberedStem stem = file_stem();
            recent_games_.update(
                ctx.files,
                *ctx.recents,
                played_record_(stem),
                ctx.clock,
                played_records_(ctx)
            );
        }
    }
    if (asks)
        asks->forget(tag);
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
        seed_navigator();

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
    place_overlay(static_cast<std::unique_ptr<Page>&&>(p));
    if (auto t = stack_.top())
        t->on_enter(ctx);
    seed_navigator();
    arm_auto_pop(ctx);
    repaint_ = true;
    return true;
}

void MenuModel::place_overlay(std::unique_ptr<Page> p) {
    const auto top = stack_.top();

    if (top && top->facts().overlay_slot) {
        stack_.replace(static_cast<std::unique_ptr<Page>&&>(p));
    } else {
        stack_.push(static_cast<std::unique_ptr<Page>&&>(p));
    }
    forget_hd_window_(stack_.top_level());
}

bool MenuModel::open_indicators(PageContext& ctx, const IndicatorBoard& board) {
    if (!stack_.empty() || !binding_.ui_capable())
        return false;
    stack_.push(make_indicator_page(board));
    if (auto top = stack_.top())
        top->on_enter(ctx);
    seed_navigator();
    arm_auto_pop(ctx);
    repaint_ = true;
    return true;
}

bool MenuModel::close_indicators(PageContext& ctx) {
    const auto top = stack_.top();
    if (!top || !top->facts().indicator_board)
        return false;
    pop_top_(ctx);
    seed_navigator();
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
    place_overlay(static_cast<std::unique_ptr<Page>&&>(p));
    if (auto top = stack_.top())
        top->on_enter(ctx);
    seed_navigator();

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
        raise_overlay(make_bootcore_page(bootcore_), ctx);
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

        if (buttons.intersects({UiEvent::Menu}) && stack_.key_owner() != PageKeys::Terminal) {
            if (osd_open()) {

                stack_.clear();
                seed_navigator();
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

    const HdKeyRemap::Axis axis = top && hd_tree() ? remap_.axis(*top, style_, buttons)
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
            top->set_selection(nav_.index());
            repaint_ = true;
        }
    }

    if (top) {
        UiEvent forwarded = *ev;
        constexpr std::uint16_t kSides = UiEvent::Left | UiEvent::Right;
        forwarded.buttons = across ? buttons.without({kSides}) : buttons;

        const HdKeyRemap::Refresh rw = hd_tree() ? remap_.refresh(*top, forwarded)
                                                 : HdKeyRemap::Refresh{forwarded, false};
        Transition t = top->handle(rw.ev);
        follow_mask_(*top);

        if (top->selection() != nav_.index())
            nav_.set_index(top->selection());
        if (rw.one_page) {
            const HdKeyRemap::Settled s = HdKeyRemap::settle(t, stack_.depth());
            if (s.dropped)
                disarm_launches_(ctx);
            t = s.t;
        }
        apply(t, ctx);

        repaint_ = true;
        out.did = true;
    }
    return out;
}

bool MenuModel::tick_top_(PageContext& ctx) {
    const auto top = stack_.top();
    if (!top)
        return false;
    const Transition t = top->on_tick(ctx);
    if (t.kind() != Transition::Kind::Stay) {
        apply(t, ctx);
        return true;
    }
    follow_mask_(*top);

    if (top->facts().wake_every_round)
        repaint_ = true;
    return false;
}

bool MenuModel::pump(PageContext& ctx, OsdRenderer& out) {
    diagnostics_.count_pump();

    sync_cells();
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
        const os::RawMonotonicClock::time_point now = ctx.clock
            ? ctx.clock->now()
            : os::RawMonotonicClock::time_point{};
        if (ctx.settings->pump(now) && osd_open())
            repaint_ = true;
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
        top->on_facts(ctx.sys, ctx.session);

        follow_mask_(*top);

        out.set_visible_rows(
            binding_.front_end() ? proto::OsdSurface::kMaxRows : osd_rows_of(top->osd_height())
        );
    }

    bool did = tick_top_(ctx);

    if (ctx.clock && deadlines_.fired(ctx.clock->now())) {
        deadlines_.consume_pop();
        if (!stack_.empty()) {
            pop_top_(ctx);
            seed_navigator();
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
            top->render(out);

            proto::InfoWindow window = top->info_window().value_or(proto::InfoWindow{});
            if (!window.empty()) {
                window = app::placed(
                    window,
                    top->info_anchor(),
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

    sync_cells();
    set_core_type(type);

    set_front_end(front_end);
    binding_.arrive();
    latch_browse_home();
    stamp_session(ctx);

    stack_.clear();
    rearm_notice_(ctx);
    resume_.forget();
    bootcore_.on_core_loaded(front_end);
    drop_owed_hd_();
    hd_focus_.clear();
    baseline_.clear();
    seed_navigator();
    arm_auto_pop(ctx);
    invalidate_surface();

    const bool rescue_reload = ctx.settings && ctx.settings->rescue().take_reload();
    if (rescue_reload && binding_.ui_capable()) {
        raise_rescue(ctx);
        return;
    }
    const bool hosted = launcher_cell_.sample().value.hosting;
    if (binding_.ui_capable() && binding_.front_end() && !hosted)
        open_root(ctx);
}

void MenuModel::on_hd_mask(
    proto::OsdMask m,
    bool front_end,
    infra::OptRef<app::UiRequestRing> asks
) {

    sync_cells();

    sdram_latch_.on_mask(m, front_end, asks);

    if (!(m == hd_mask_)) {
        hd_mask_ = m;

        stack_.for_each_live(MaskRebuildPass{*this, items_});
        seed_navigator();
        repaint_ = true;
    }
}

void MenuModel::on_info(app::InfoId id, PageContext& ctx) {

    sync_cells();
    if (id == app::InfoId::SaveWritten)
        baseline_.rebase(items_, mirror_.status_words());

    if (!binding_.ui_capable()) {
        diagnostics_.refuse_info();
        return;
    }
    (void)push_info(ctx, id);
}

void MenuModel::on_mount_refused(svc::MountRefusal reason, PageContext& ctx) {

    sync_cells();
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

    sync_cells();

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
    return factory_.browse_home();
}

app::RememberedStem MenuModel::file_stem() const noexcept {
    return factory_.file_stem();
}

void MenuModel::stamp_session(PageContext& ctx) const noexcept {
    ctx.session.core_loaded = binding_.ui_capable() && !binding_.front_end();
    ctx.session.front_end = binding_.front_end();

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

void MenuModel::sync_cells() {
    CoreCellMirror::Changed c = mirror_.sync();
    if (c.table)
        set_item_table(static_cast<proto::ItemTable&&>(*c.table));
    if (c.repaint)
        repaint_ = true;
}

void MenuModel::drop_pages_() noexcept {
    note_core_page_();
    stack_.clear();
    drop_owed_hd_();
    seed_navigator();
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

void MenuModel::close_osd() noexcept {
    TASTY_SEAT_BODY(MenuModel);
    if (stack_.any_runs_a_process()) {
        diagnostics_.refuse_close();
        return;
    }
    drop_pages_();
}

void MenuModel::close_for_fatal(PageContext& ctx) noexcept {
    TASTY_SEAT_BODY(MenuModel);
    disarm_launches_(ctx);
    drop_pages_();
}

void MenuModel::set_item_table(proto::ItemTable t) {

    if (!(t == items_))
        baseline_.clear();
    items_ = std::move(t);

    hd_mask_ = proto::OsdMask{};
    pause_row_ = proto::place_standard_item(items_, proto::StandardItem::PauseOnOsd);
    verbs_ = declared_core_verbs(items_.core_name());
    drop_pages_();
    resume_.forget();
    invalidate_surface();
}

BuildEnv MenuModel::build_env(proto::SubmenuNo page) const noexcept {
    return factory_.build_env(page);
}

PageId MenuModel::core_root_() const {
    for (const RootRow& row : kRootArms) {
        if (row.arm != RootArm::HdMenu && factory_.root_arm_holds(row.arm))
            return row.page;
    }
    return PageId::System;
}

void MenuModel::open_root(PageContext& ctx) {
    if (!stack_.empty())
        return;
    if (!binding_.ui_capable())
        return;

    hd_classic_ = core_root_();

    if (hd_open_waits_()) {
        if (!hd_open_owed_)
            hd_open_owed_ = ctx.clock ? ctx.clock->now() : os::RawMonotonicClock::time_point{};
        return;
    }

    for (const RootRow& row : kRootArms) {
        if (!factory_.root_arm_holds(row.arm)) {
            if (row.arm != RootArm::HdMenu)
                diagnostics_.refuse_root_arm();
            continue;
        }

        auto p = make_page(row.page, PageArg{}, ctx);
        if (p == nullptr)
            continue;
        if (row.arm == RootArm::System && binding_.front_end()) {

            p->set_selection(system_row_of(SystemItem::Exit));
        }
        stack_.push(static_cast<std::unique_ptr<Page>&&>(p));
        forget_hd_window_(stack_.top_level());
        if (auto top = stack_.top())
            top->on_enter(ctx);
        reopen_core_page_(ctx);

        if (binding_.front_end() && row.page == PageId::System) {
            if (auto sys = stack_.top())
                apply(sys->open_root_child(ctx), ctx);
        }
        hd_awaits_sink_ = hd_presence_.awaits_display() ? std::optional{root_shape_()}
                                                        : std::nullopt;
        seed_navigator();
        arm_auto_pop(ctx);
        repaint_ = true;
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

bool MenuModel::offer_user_hold(UserHold hold) {
    TASTY_SEAT_BODY(MenuModel);
    auto page = stack_.focus_top();
    if (!page || !page->take_user_hold(hold))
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
    if (ctx.front_end_bg->offer(binding_.front_end()) != FrontEndBgOffer::Offered)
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
        if (binding_.ui_capable())
            apply(cores_.open(ctx, false), ctx);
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
    stack_.clear();
    drop_owed_hd_();
    stack_.push(make_rescue_page(ctx.settings));
    forget_hd_window_(stack_.top_level());
    if (auto page = stack_.top())
        page->on_enter(ctx);
    seed_navigator();
    arm_auto_pop(ctx);
    invalidate_surface();
    repaint_ = true;
}

}
