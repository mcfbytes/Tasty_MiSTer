// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ui_round.h"

#include "ui/reset_combo_ask.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>
#include <utility>

#include "app/config_follower.h"
#include "app/hd/hd_osd_screen.h"
#include "app/hps_framebuffer.h"
#include "app/info_origin.h"
#include "app/info_plane.h"
#include "app/hd/page_description.h"
#include "app/link_event_dispatch.h"
#include "app/notice_list.h"
#include "app/mt32_usb_desk.h"
#include "app/output_geometry.h"
#include "app/picture_place_desk.h"
#include "app/recents/recents_store.h"
#include "app/recents/ui_write_lane.h"
#include "app/trial.h"
#include "app/video_pump.h"
#include "proto/osd_rotation.h"
#include "proto/types.h"
#include "svc/config/menu_confirm.h"
#include "svc/ini_catalog.h"
#include "svc/nic_status.h"
#include "ui/connect_port.h"
#include "ui/connect_text.h"
#include "ui/controller_port.h"
#include "ui/host_sampler.h"
#include "ui/key_decoder.h"
#include "ui/osd_visible_file.h"
#include "ui/page_ask.h"
#include "ui/page_id.h"
#include "ui/page_kind.h"
#include "ui/settings/settings_port.h"
#include "ui/tape_window.h"
#include "ui/types.h"
#include "ui/ui_event.h"

#include <linux/input-event-codes.h>

namespace mister::ui {

namespace {

using app::hd::IconId;

bool user_tap_skips(PageId top) noexcept {
    return top == PageId::HdDefineWizard || top == PageId::JoyMap || top == PageId::ButtonRemap;
}

std::optional<app::InfoId> info_of(svc::NicRefusal why) noexcept {
    switch (why) {
        case svc::NicRefusal::None:
            return std::nullopt;
        case svc::NicRefusal::Unproven:
            return app::InfoId::NicUnproven;
        case svc::NicRefusal::Link:
            return app::InfoId::NicLinkRefused;
        case svc::NicRefusal::Start:
            return app::InfoId::NicStartFailed;
    }
    return std::nullopt;
}

UiButtonMask chord_of(app::input::KeyIntent intent) noexcept {
    if (intent == app::input::KeyIntent::MenuWithAlt)
        return UiButtonMask{UiEvent::Alt};
    if (intent == app::input::KeyIntent::MenuWithWin)
        return UiButtonMask{UiEvent::Win};
    return {};
}

}

svc::MenuConfirm UiRound::confirm_face(const PageContext& ctx) {
    if (!ctx.settings)
        return svc::MenuConfirm::East;
    const std::optional<svc::SettingNumber>
        swap = ctx.settings->in_force(svc::SettingId::MenuSwapConfirm).as_number();
    return swap ? svc::menu_confirm_of(*swap) : svc::MenuConfirm::East;
}

app::hd::HdStatusSlots UiRound::header_slots(const HeaderFacts& facts) noexcept {
    using app::hd::HdHeaderSlot;
    app::hd::HdStatusSlots out{};
    if (facts.connect) {
        out.set(HdHeaderSlot::Net, net_icon(*facts.connect));
        out.set(HdHeaderSlot::Bluetooth, bt_icon(*facts.connect, facts.bt_pairing));
    }
    if (facts.kernel == os::KernelRt::PreemptRt)
        out.set(HdHeaderSlot::Rt, IconId::RealTime);
    if (facts.changes_pending)
        out.set(HdHeaderSlot::Pending, IconId::Changes);
    if (facts.core_unsaved)
        out.set(HdHeaderSlot::Unsaved, IconId::MarkUnsaved);
    if (facts.alt_ini)
        out.set(HdHeaderSlot::Profile, IconId::Profile);
    if (facts.sdram.intersects(proto::kSdramPresent))
        out.set(HdHeaderSlot::Sdram, IconId::Sdram);
    out.clock = facts.clock;
    out.indicators = facts.indicators;
    return out;
}

bool UiRound::on(const proto::LinkEvent::ButtonLevel& b) noexcept {
    TASTY_SEAT_BODY(UiRound);
    buttons_.on_level(b, clock_);
    return false;
}

void UiRound::on(const app::input::RawKeyEdge& edge) noexcept {
    TASTY_SEAT_BODY(UiRound);
    keys_drained_.add();

    if (edge.intent == app::input::KeyIntent::CoreF11) {
        show_tape_();
        return;
    }

    if (edge.intent == app::input::KeyIntent::IniSwitch && model_.allow_cfg_switch()) {
        const app::UiRequest::SwitchIni ask{.ini = svc::ini_choice_of_direction(edge.code)};
        (void)push_ask(ctx_.ui_requests, ask);
        return;
    }

    if (edge.intent == app::input::KeyIntent::KeepPicture
        || edge.intent == app::input::KeyIntent::CancelPicture) {
        if (!ctx_.picture)
            return;
        if (edge.intent == app::input::KeyIntent::KeepPicture) {
            ctx_.picture->keep();
        } else {
            ctx_.picture->cancel();
        }
        return;
    }

    if (const std::optional<proto::ResetEdge> reset = reset_combo_edge(edge)) {
        ask_reset_(*reset);
        return;
    }
    proto::KeyCode code = edge.code.wire_key();
    if (edge.intent == app::input::KeyIntent::HotkeyRepeat) {
        model_.repeat_hotkey(code, ctx_);
        return;
    }
    if (!edge.pressed)
        code = code.with_release();

    const bool fired_break = menu_hold_.on_code(code, clock_.now());
    if (fired_break)
        decoder_.menu_release_withheld();

    if (!HotkeyVerbs::claims(edge.code) && idle_clock_.on_key(edge))
        return;
    if (fired_break)
        return;

    if (!model_.hd_tree()
        && !model_.keys_captured()
        && front_end_.on_key(edge, model_.status_words(), model_.front_end_live(), ui_tx_))
        return;
    decoder_.push_raw(code, chord_of(edge.intent));
}

bool UiRound::on(const proto::LinkEvent::OsdMask& m) noexcept {
    TASTY_SEAT_BODY(UiRound);
    model_.on_hd_mask(m.mask, m.front_end, ctx_);
    return false;
}

bool UiRound::on(const proto::LinkEvent::PolledWord& w) {
    TASTY_SEAT_BODY(UiRound);
    const std::string_view text = info_.decode(w);
    if (text.empty())
        return false;
    model_.post_notice(text, cores::NoticeHold::Info, w.bind_gen);
    return true;
}

bool UiRound::take_notices_() {
    TASTY_SEAT_BODY(UiRound);
    bool posted = false;
    if (info_notices_ && info_notice_reader_.take_if_changed(*info_notices_, info_notice_)) {
        if (const std::string_view text = info_.decode(info_notice_); !text.empty()) {
            model_.post_notice(text, cores::NoticeHold::Info, info_notice_.bind_gen);
            posted = true;
        }
    }
    if (core_notice_ && core_notice_reader_.take_if_changed(*core_notice_, core_notice_record_)) {
        model_.post_notice(
            core_notice_record_.text.view(),
            core_notice_record_.hold,
            core_notice_record_.gen,
            core_notice_record_.over
        );
        posted = true;
    }
    app::ServantNoticeRecord record{};
    if (disk_notices_
        && disk_notice_reader_.take_if_changed(*disk_notices_, record)
        && post_servant_(record, disk_told_))
        posted = true;
    if (cart_notices_
        && cart_notice_reader_.take_if_changed(*cart_notices_, record)
        && post_servant_(record, cart_told_))
        posted = true;
    return posted;
}

bool UiRound::post_servant_(const app::ServantNoticeRecord& record, infra::Tally& told) {
    TASTY_SEAT_BODY(UiRound);
    if (record.count == told)
        return false;
    told = record.count;
    constexpr std::string_view kCartSaved = "Cart image saved.";
    switch (record.notice) {
        case cores::ServantNotice::None:
            break;
        case cores::ServantNotice::WriteError:
            model_.post_result("Write error", model_.conf_gen());
            return true;
        case cores::ServantNotice::CartSaved:
            model_.post_notice(kCartSaved, cores::NoticeHold::Info, model_.conf_gen());
            return true;
        case cores::ServantNotice::CartSaveAnswered:
            model_.post_result(kCartSaved, model_.conf_gen());
            return true;
    }
    return false;
}

void UiRound::list_nic_refusal_() {
    TASTY_SEAT_BODY(UiRound);
    svc::NicStatus now{};
    if (!nic_ || !ctx_.notices || !nic_reader_.take_if_changed(*nic_, now))
        return;
    if (now.picks_refused == nic_told_)
        return;
    nic_told_ = now.picks_refused;
    if (const std::optional<app::InfoId> id = info_of(now.refusal))
        ctx_.notices->add({.id = *id});
}

void UiRound::show_tape_() {
    TASTY_SEAT_BODY(UiRound);
    if (!tape_)
        return;
    const auto sample = tape_->sample();
    if (!sample || !sample.value)
        return;
    model_.post_notice(tape_window_text(*sample.value), cores::NoticeHold::Info, model_.conf_gen());
}

bool UiRound::take_link(const proto::LinkEvent& ev) noexcept {
    TASTY_SEAT_BODY(UiRound);
    return infra::dispatch<app::LinkEventMenuRoutes>(ev, *this);
}

bool UiRound::misrouted(const proto::LinkEvent&) noexcept {
    TASTY_SEAT_BODY(UiRound);
    link_event_misrouted_.add();
    return false;
}

static_assert(app::LinkEventMenuSink<UiRound>);

bool UiRound::poll_buttons(const app::UiPassWork& work) {

    bool drained = work.link_events;
    if (apply_acts_(buttons_.on_core_edge(binding_.core_edges(), model_.front_end(), clock_)))
        drained = true;
    const os::RawMonotonicClock::time_point now = clock_.now();
    if (apply_acts_(buttons_.sample_osd(now, kRescueHold, work.playlist)))
        drained = true;

    if (apply_acts_(buttons_.sample_user(now, model_.menu_has_focus())))
        drained = true;
    return drained;
}

bool UiRound::apply_acts_(PanelButtons::Acts acts) {
    bool woke = false;
    for (const PanelButtons::Act act : PanelButtons::kActOrder) {
        if (acts.contains(act) && apply_act_(act))
            woke = true;
    }
    return woke;
}

bool UiRound::apply_act_(PanelButtons::Act act) {
    using Act = PanelButtons::Act;
    switch (act) {
        case Act::CoreEdgeReset:
            menu_hold_.reset();
            return false;
        case Act::BootHold:
            boot_rescue_ = true;
            return false;
        case Act::OsdLongPress: {

            const auto top = model_.stack().top();
            if (top && top->facts().takes_osd_button_backspace) {
                decoder_.push_synth(proto::KeyCode{KEY_BACKSPACE}.with_release());
                button_injects_.add();
                return true;
            }
            if (model_.global_hotkeys_allowed()) {
                model_.open_bt_pairing(ctx_);
            } else {
                bt_route_refusals_.add();
            }
            return false;
        }
        case Act::OsdRescueHold:

            rescue_holds_.add();
            begin_rescue_();
            return true;
        case Act::OsdTap:

            if (idle_clock_.on_tap())
                return true;
            decoder_.push_synth(proto::KeyCode{KEY_F12}.with_release());
            button_injects_.add();
            return true;
        case Act::UserHoldEnd:
            return model_.offer_user_hold(UserHold::Ended, ctx_);
        case Act::UserLongPress:

            return model_.offer_user_hold(UserHold::Began, ctx_)
                || model_.open_define_buttons(ctx_);
        case Act::UserTap:

            if (model_.stack().focus_id() == PageId::UsbWait)
                return model_.offer_user_hold(UserHold::Began, ctx_);
            if (!user_tap_skips(model_.stack().top_id()))
                return false;
            decoder_.push_synth(proto::KeyCode{KEY_ALTERASE});
            button_injects_.add();
            return true;
        case Act::UserRelease:
            ask_user_reset_();
            return false;
        case Act::kCount:
            break;
    }
    std::unreachable();
}

void UiRound::begin_rescue_() {
    using RescueRef = infra::OptRef<RescueSession>;
    const RescueRef rescue = ctx_.settings ? RescueRef{ctx_.settings->rescue()} : RescueRef{};
    if (model_.rescue_open()) {
        if (!rescue || !rescue->ask(app::RescueAct::NextAnalogSet))
            rescue_refusals_.add();
        model_.request_repaint();
        return;
    }

    model_.raise_rescue(ctx_);
    if (!rescue || !rescue->ask(app::RescueAct::SafePicture))
        rescue_refusals_.add();
}

void UiRound::ask_user_reset_() {
    ask_reset_(proto::ResetEdge::user_button());
}

void UiRound::ask_reset_(proto::ResetEdge edge) {
    const app::UiRequest::ResetCore ask{.edge = edge, .scope = app::CoreScope{model_.conf_gen()}};
    if (!push_ask(ctx_.ui_requests, ask)) {
        user_reset_refusals_.add();
        return;
    }
    user_resets_asked_.add();
}

bool UiRound::terminal_owns_keys_() const noexcept {
    return model_.stack().key_owner() == PageKeys::Terminal;
}

bool UiRound::console_view_up_() const noexcept {
    return model_.stack().holds(PageId::FbTerminal);
}

bool UiRound::publish_visibility(proto::LinkOp::OsdShow show, proto::OsdTarget target) {
    vis_pubs_.add();
    const proto::LinkOp::SetOsdVisible op{.show = show, .target = target};

    if (!ui_tx_.push(op)) {
        ui_tx_drops_.add();
        return false;
    }
    return true;
}

void UiRound::publish_focus_(std::optional<proto::LinkOp::OsdShow> published_show) {
    const app::input::KeyFocus closed = ctx_.picture && ctx_.picture->adjusting()
        ? app::input::KeyFocus::Picture
        : app::input::KeyFocus::Core;
    const app::input::KeyFocus focus = terminal_owns_keys_()
        ? app::input::KeyFocus::Terminal
        : (last_show_ == proto::LinkOp::OsdShow::Menu
               ? (model_.allow_cfg_switch() ? app::input::KeyFocus::MenuIniSwitch
                                            : app::input::KeyFocus::Menu)
               : closed);
    const bool focus_edge = focus != last_focus_;
    if (focus_edge) {
        last_focus_ = focus;
        key_focus_.publish(focus);
    }
    if (focus_edge || published_show.has_value()) {
        osd_file_.on_visible(app::input::raises_osd_gate(focus));
    }
}

void UiRound::settle() noexcept {
    TASTY_SEAT_BODY(UiRound);
    if (hd_)
        hd_->release_console();
}

void UiRound::boot_witness() {
    TASTY_SEAT_BODY(UiRound);
    osd_file_.on_visible(last_show_ == proto::LinkOp::OsdShow::Menu);
}

void UiRound::forget_cells() noexcept {
    TASTY_SEAT_BODY(UiRound);
    model_.forget_cells(ctx_.session);
    front_end_.drop_pending();
    if (hd_)
        hd_->on_core_switch();
}

void UiRound::publish_page_record() {
    const auto us_of = [](std::int64_t ns) noexcept {
        return static_cast<std::uint32_t>(std::clamp<std::int64_t>(ns / 1000, 0, UINT32_MAX));
    };
    const PageStack& st = model_.stack();
    const MenuDiagnostics::Counters counters = model_.diagnostics().counters();
    app::UiPageRecord rec{
        st.open_pages(),
        label_of(st.top_id()),
        vis_pubs_,
        counters.cell_refusals,
        counters.page_refusals
    };

    if (ctx_.mt32)
        rec.page_refusals = rec.page_refusals.sum(ctx_.mt32->refusals());
    rec.button_levels = buttons_.button_levels();
    rec.button_edges = buttons_.button_edges();
    rec.button_longs = buttons_.button_longpresses();
    rec.button_injects = button_injects_;
    rec.button_core_resets = buttons_.button_core_resets();
    rec.button_actions = buttons_.button_actions();
    rec.last_hold_ms = static_cast<std::uint32_t>(buttons_.last_hold().count());
    const app::recents::RecentGames& rg = model_.recent_games();
    rec.recent_build_us = us_of(rg.build_ns());
    rec.recent_update_us_max = us_of(rg.update_ns_max());

    rec.lane_refusals = writes_ ? writes_->refusals() : infra::Tally{};
    rec.lane_failures = writes_ ? writes_->failures() : infra::Tally{};
    rec.store_errors = ctx_.recents ? ctx_.recents->errors() : infra::Tally{};
    rec.kind = kind_of(st.top_id());
    rec.keys = terminal_owns_keys_() ? app::UiKeyOwner::Console : app::UiKeyOwner::Menu;
    page_cell_.publish(rec);
}

bool UiRound::host_board_(os::RawMonotonicClock::time_point now) {
    bool moved = false;
    if (!board_.active().is_empty() && model_.stack().empty()) {
        moved = model_.open_indicators(ctx_);
    }
    const auto up_page = model_.stack().top();
    const bool up = up_page && up_page->facts().indicator_board;

    const bool shown_on_hd = hd_ && model_.hd_tree();
    const bool changed = board_.round(
        now,
        up || shown_on_hd ? board_.active() : app::IndicatorSet{}
    );
    if (up && board_.active().is_empty())
        moved = model_.close_indicators(ctx_) || moved;
    if (changed && up)
        model_.request_repaint();
    return moved || changed;
}

std::optional<app::InfoPlane> UiRound::info_plane_() const noexcept {
    if (!video_)
        return std::nullopt;
    const app::VideoGeometryRecord geo = video_->geometry_record();
    return app::info_plane_for(
        app::InfoPlaneFacts{
            .rotation = proto::osd_rotations_for(ctx_.osd_rotate, video_->spd_rotation()),
            .direct_video = video_->direct_video(),
            .hd_style = hd_ && model_.style().hd(),
            .output = output_ ? output_->output_size() : app::OutputSize{},
            .core_lines = geo.valid ? std::optional{app::OutputPixels::of(geo.height)}
                                    : std::nullopt,
        }
    );
}

void UiRound::tick_autosave_([[maybe_unused]] os::RawMonotonicClock::time_point now) {

    if (menu_focus_) {
        const bool focus = model_.menu_has_focus();
        if (!last_menu_focus_ || *last_menu_focus_ != focus) {
            last_menu_focus_ = focus;
            menu_focus_->publish(focus);
        }
    }
    if (!autosave_ || !save_director_)
        return;
    const app::AutosaveKnobsCell::Sample knobs = autosave_->sample();
    const app::SaveDirectorCell::Sample status = save_director_->sample();
    const AutosaveClock::Inputs in{
        .knobs = knobs ? knobs.value : app::AutosaveKnobs{},
        .status = status ? std::optional<app::SaveDirectorStatus>{status.value} : std::nullopt,
    };
    (void)autosave_clock_.round(in, board_);
}

struct UiRound::Pass {
    app::UiPassWork work{};
    bool drained = false;
    bool hd_switchable = false;
    bool autosave_on = false;
    bool console_view = false;
    bool fb_terminal = false;
    app::IdleKnobsCell::Sample idle_knobs{};
    bool idle = false;
    os::RawMonotonicClock::time_point now{};
    app::UiRoundEdge edge{};
};

app::UiRoundEdge UiRound::compose_(app::UiPassWork work) {
    const PublishOnExit republish{this};
    ticks_.add();

    Pass pass{.work = work, .drained = work.menu_keys};
    for (const UiPassStep& s : kUiPassSteps)
        run_(s.step, pass);
    return pass.edge;
}

void UiRound::run_(UiPassStep::Step step, Pass& pass) {
    using S = UiPassStep::Step;
    switch (step) {
        case S::Notices:
            list_nic_refusal_();
            if (model_.drain_notices(ctx_))
                pass.drained = true;
            return;
        case S::Buttons:
            if (poll_buttons(pass.work))
                pass.drained = true;
            return;
        case S::MenuKeyHold:
            fire_menu_hold_(pass);
            return;
        case S::BootHold:
            spend_boot_hold_(pass);
            return;
        case S::InfoNotice:
            if (take_notices_())
                pass.drained = true;
            return;
        case S::Board:
            if (host_board_(clock_.now()))
                pass.drained = true;
            return;
        case S::Controllers:
            if (ctx_.controllers && ctx_.controllers->pump() && model_.osd_open())
                model_.request_repaint();
            return;
        case S::HdVerdict:
            if (hd_)
                model_.follow_hd_presence(hd_presence_(), ctx_);
            return;
        case S::Wake:
            wake_(pass);
            return;
        case S::Settings:
            pump_settings_(pass);
            return;
        case S::Pump:
            pump_(pass);
            return;
        case S::FrontEnd:
            round_front_end_();
            return;
        case S::IniName:
            follow_ini_();
            return;
        case S::IdleClock:
            round_idle_clock_(pass);
            return;
        case S::Autosave:

            tick_autosave_(pass.now);
            return;
        case S::Loads:
            round_loads_(pass);
            return;
        case S::HdScreen:
            tick_hd_();
            return;
        case S::HdSettle:
            if (hd_) {
                model_.follow_hd_presence(hd_presence_(), ctx_);
                watch_hd_faults_(pass.now);
            }
            return;
        case S::Edge:
            pass.edge = edge_(pass);
            return;
        case S::kCount:
            break;
    }
    std::unreachable();
}

void UiRound::fire_menu_hold_(Pass& pass) {
    const os::RawMonotonicClock::time_point key_now = clock_.now();
    if (const std::optional<MenuKeyHold::Time> due = menu_hold_.due(kRescueHold);
        due && key_now >= *due && menu_hold_.fire(key_now, kRescueHold)) {
        rescue_holds_.add();
        begin_rescue_();
        pass.drained = true;
    }
}

void UiRound::spend_boot_hold_(Pass& pass) {
    if (boot_rescue_) {
        boot_rescue_ = false;
        rescue_holds_.add();
        begin_rescue_();
        pass.drained = true;
    }
}

void UiRound::wake_(Pass& pass) {

    const bool deadline_due = model_.deadline_due(clock_.now());
    const auto top = model_.stack().top();
    const bool page_poll = top && top->facts().wake_every_round;

    pass.hd_switchable = hd_switchable_();
    if (pass.hd_switchable != ctx_.session.hd_switchable)
        model_.request_repaint();

    if (autosave_) {
        const app::AutosaveKnobsCell::Sample sampled = autosave_->sample();
        pass.autosave_on = sampled && sampled.value.enabled;
    }
    if (pass.autosave_on != ctx_.session.autosave)
        model_.request_repaint();

    ctx_.session.info_origin = app::info_origin_y(
        video_ && video_->direct_video(),
        fb_ && fb_->raised()
    );
    ctx_.session.info_plane = info_plane_();

    pass.idle_knobs = idle_.sample();
    pass.fb_terminal = pass.idle_knobs && pass.idle_knobs.value.fb_terminal;
    pass.console_view = pass.fb_terminal && !(video_ && video_->direct_video());

    const bool header_clock_due = hd_
        && model_.osd_open()
        && model_.hd_tree()
        && header_clock_due_.expired(clock_);
    pass.idle = !pass.drained
        && !page_poll
        && !decoder_.pending()
        && !model_.repaint_pending()
        && !model_.cells_pending()
        && !model_.connect_pending(ctx_)
        && !model_.settings_pending(ctx_, clock_.now())
        && !model_.status_pending(ctx_)
        && !model_.volume_pending(ctx_)
        && !deadline_due
        && !header_clock_due
        && !(ctx_.picture && ctx_.picture->ending_owed());
}

void UiRound::pump_settings_(const Pass& pass) {
    if (pass.idle || !ctx_.settings)
        return;
    const SettingsPort::Moved moved = ctx_.settings->pump(clock_.now());
    if (moved.config && pass.work.follower)
        pass.work.follower->follow(ctx_.settings->config());
    if (moved.any && model_.osd_open())
        model_.request_repaint();
}

void UiRound::pump_(Pass& pass) {

    while (ctx_.ui_requests) {
        const auto start = ctx_.ui_requests->take_start();
        if (!start)
            break;
        slot_starts_.set(start->gen, start->row, start->path.view());
    }
    if (!pass.idle) {
        pumps_.add();
        header_clock_due_ = os::Deadline::in(clock_, kHeaderClockTick);

        const HostSample host = sampler_.snapshot();
        ctx_.sys = host.sys;
        ctx_.status = host.bar;
        ctx_.session.hd_switchable = pass.hd_switchable;
        ctx_.session.autosave = pass.autosave_on;
        ctx_.session.console_view = pass.console_view;
        ctx_.session.fb_terminal = pass.fb_terminal;
        samples_.add();

        (void)model_.pump(ctx_, renderer_);
    }
}

void UiRound::round_front_end_() {

    front_end_.round(
        model_.status_words(),
        model_.front_end() && !model_.launcher_hosting() && !console_view_up_(),
        ctx_.ui_requests
    );
    console_flag_.round(
        model_.status_words(),
        {.front_end = model_.front_end_live(), .console = fb_ && fb_->shows_console()},
        ui_tx_
    );
}

void UiRound::follow_ini_() {

    const app::IniCell::Sample catalog = ini_.sample();
    if (catalog.generation != ini_name_gen_) {
        ini_name_gen_ = catalog.generation;
        ini_name_ = catalog ? std::string{catalog.value.active_name()} : std::string{};
        alt_ini_ = catalog && catalog.value.active != svc::IniChoice::Main;
    }
}

void UiRound::round_idle_clock_(Pass& pass) {

    pass.now = clock_.now();
    const app::IdleKnobsCell::Sample knobs = pass.idle_knobs;
    const auto live_top = model_.stack().top();
    const FrontEndIdleClock::Result idle_state = idle_clock_.round(
        FrontEndIdleClock::Inputs{
            .now = pass.now,
            .any_key = model_.take_menu_key_read(),
            .on_front_page = live_top && live_top->facts().front_page,
            .front_end = model_.front_end(),
            .knobs_published = static_cast<bool>(knobs),
            .knobs = knobs ? knobs.value : app::IdleKnobs{},
        }
    );
    if (idle_state.ctl) {
        const bool landed = ui_tx_.push(proto::LinkOp::MenuCtl{.enable = *idle_state.ctl});
        idle_clock_.ctl_pushed(landed);
    }
}

void UiRound::round_loads_(const Pass& pass) {
    if (!hd_)
        return;

    const MenuDiagnostics::ProgressHeard heard = model_.diagnostics().progress_heard();
    const MenuDiagnostics::ForecastHeard forecast = model_.diagnostics().forecast_heard();
    loads_.round(
        LoadWatch::Inputs{
            .now = pass.now,
            .asks = ctx_.ui_requests ? infra::OptRef<const app::UiRequestRing>{*ctx_.ui_requests}
                                     : infra::OptRef<const app::UiRequestRing>{},
            .progress = heard.last,
            .heard = heard.count,
            .forecast = {.estimate = forecast.last, .tag = forecast.tag, .heard = forecast.count},
            .warm = hd_->covers_hdmi(),
            .core = model_.item_table().core_name()
        }
    );
}

void UiRound::tick_hd_() {
    if (!hd_)
        return;
    app::hd::PageDescription described{};
    const app::hd::PageDescription* page = nullptr;

    const auto post_pump_top = model_.stack().top();
    const bool lone_bar = post_pump_top && post_pump_top->facts().loading_bar;

    const bool outranked = post_pump_top && post_pump_top->facts().outranks_load;
    const bool load_owns = model_.style().hd()
        && (loads_.active() || lone_bar)
        && !model_.menu_has_focus()
        && !outranked;
    if (load_owns) {
        if (loads_.shown()) {
            loads_.describe(described);
            page = &described;
        }
    } else if (model_.hd_tree() && model_.describe_top(described, ctx_)) {
        page = &described;
    }
    if (page)
        described.confirm = confirm_face(ctx_);

    const bool changes_pending = ctx_.settings
        && (ctx_.settings->queued() || ctx_.settings->awaiting_any() != svc::ApplyClass::Live);
    const app::hd::HdStatusSlots slots = header_slots(
        HeaderFacts{
            .connect = infra::OptRef<const ConnectViews>{ctx_.connect.views()},
            .bt_pairing = model_.bt_pairing_active(),
            .kernel = ctx_.sys.kernel,
            .changes_pending = changes_pending,
            .core_unsaved = model_.core_options_unsaved(),
            .alt_ini = alt_ini_,
            .sdram = model_.sdram_cfg(),
            .clock = ctx_.status.hd_clock,
            .indicators = page ? board_.active() : app::IndicatorSet{}
        }
    );
    hd_->tick(
        infra::opt_ref_of(page),
        model_.pause_badge(),
        slots,
        model_.style().look(),
        front_end_.bg(),
        idle_clock_.idle(),
        model_.front_end() ? std::string_view{ini_name_} : std::string_view{},
        model_.hd_under()
    );
}

app::UiRoundEdge UiRound::edge_(const Pass& pass) const {

    const bool nag_on_top = model_.stack().top_id() == PageId::FbTerminal;
    const bool vga_only = !model_.rescue_open() && ((hd_ && hd_->intends_hdmi()) || nag_on_top);
    const proto::OsdTarget menu_target = vga_only ? proto::OsdTarget::Vga : proto::OsdTarget::All;
    return app::UiRoundEdge{
        .pumped = !pass.idle,
        .target = model_.stack().top() && model_.stack().top()->facts().indicator_board
            ? board_.target()
            : menu_target,
        .menu_present = model_.menu_present()
    };
}

void UiRound::publish_edges_(const app::UiRoundEdge& edge) {
    const infra::Tally pubs = vis_pubs_;
    const proto::OsdTarget target = edge.target;

    const auto top = model_.stack().top();
    const bool dark = top && top->facts().osd_dark;
    const bool owed = vis_unlatched_ || target != last_target_ || dark != last_dark_;
    const proto::LinkOp::OsdShow show = edge.pumped || vis_unlatched_ ? model_.osd_show()
                                                                      : last_show_;

    const bool awake = idle_clock_.idle() == app::hd::FrontEndIdle::Awake;
    std::optional<proto::LinkOp::OsdShow> vis_edge{};
    const bool moved = show != last_show_ || target != last_target_ || dark != last_dark_;
    if (awake && (edge.pumped ? moved : owed)) {

        if (last_show_ == proto::LinkOp::OsdShow::Menu && show != last_show_)
            decoder_.reset();

        if (publish_visibility(dark ? proto::LinkOp::OsdShow::Off : show, target)) {
            last_show_ = show;
            last_target_ = target;
            last_dark_ = dark;
            vis_unlatched_ = false;
            vis_edge = show;
        } else {
            vis_unlatched_ = true;
        }
    }
    publish_focus_(vis_edge);
    if (vis_pubs_ != pubs)
        publish_page_record();
}

app::hd::HdPresenceFacts UiRound::hd_facts_() const {
    TASTY_SEAT_BODY(UiRound);
    return app::hd::HdPresenceFacts{
        .style_on = model_.style().hd(),
        .direct_video = video_ && video_->direct_video(),
        .sink_detached = video_ && video_->hdmi_sink_detached(),
    };
}

app::hd::HdPresence UiRound::hd_presence_() const {
    TASTY_SEAT_BODY(UiRound);
    if (!hd_)
        return app::hd::HdPresence::absent(app::hd::HdAbsence::NoFramebuffer);
    return hd_->presence(hd_facts_());
}

bool UiRound::hd_switchable_() const {
    TASTY_SEAT_BODY(UiRound);
    if (!hd_)
        return false;
    app::hd::HdPresenceFacts facts = hd_facts_();
    facts.style_on = true;
    const app::hd::HdPresence would = hd_->presence(facts);
    return would.is_present() || would.is_pending();
}

void UiRound::watch_hd_faults_(os::RawMonotonicClock::time_point now) {
    TASTY_SEAT_BODY(UiRound);
    const std::optional<os::RawMonotonicClock::time_point> owed = model_.hd_open_owed_since();
    if (const std::optional<app::hd::HdRendererFault> cause = model_.hd_presence().fault();
        cause && (owed || model_.hd_tree())) {
        take_fatal_(*cause);
        return;
    }
    if (owed && now - *owed >= app::hd::kHdReadyBound)
        take_fatal_(app::hd::HdRendererFault::NeverReady);
}

void UiRound::take_fatal_(app::hd::HdRendererFault cause) {
    TASTY_SEAT_BODY(UiRound);
    if (fatal_taken_)
        return;
    fatal_taken_ = cause;
    const std::string_view name = app::hd::hd_renderer_fault_name(cause);
    std::fprintf(
        stderr,
        "mister: HD renderer fault: %.*s; the firmware ends\n",
        static_cast<int>(name.size()),
        name.data()
    );
    if (fatal_cell_)
        fatal_cell_->publish(app::hd::HdFatal{.cause = cause});
    if (main_stop_)
        main_stop_->request();
    model_.close_for_fatal(ctx_);
}

}
