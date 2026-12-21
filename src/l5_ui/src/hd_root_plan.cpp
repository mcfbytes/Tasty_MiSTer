// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_root_plan.h"

#include <array>
#include <memory>

#include "app/cmd_verb_sink.h"
#include "app/bitstream_resolve.h"
#include "app/recents/recent_games.h"
#include "app/session_identity.h"
#include "app/ui_request.h"
#include "proto/save_trigger.h"
#include "ui/core_port.h"
#include "ui/core_verbs.h"
#include "ui/hd_label.h"
#include "ui/hd_plan_inputs.h"
#include "ui/now_playing.h"
#include "ui/option_item.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/settings/settings_port.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/status_setting_rows.h"
#include "ui/placement.h"
#include "infra/tally.h"

namespace mister::ui {
namespace {

constexpr std::array<std::string_view, 1> kResetBody{"Reset the game?"};
constexpr std::array<std::string_view, 2> kMainMenuBody{
    "Close the game and return",
    "to the main menu?",
};

bool offered(const OptionItem& it) noexcept {
    return it.drawn_row.has_value() && it.selectable_index.has_value() && !it.disabled;
}

Placement placement_of(ConfigSlotsMode mode) noexcept {
    return mode == ConfigSlotsMode::Save ? Placement::SaveState : Placement::LoadState;
}

}

HdRootPlan::HdRootPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      now_playing_(in.now_playing),
      recent_games_(in.recent_games),
      verbs_(in.verbs),
      table_settings_(in.classic == PageId::CoreSettings),
      facts_(in.facts),
      env_(in.env),
      resume_inner_(HdCloseRow::Spec{.label = "Resume", .tier = kTier}),
      media_inner_(HdPushRow::Spec{.label = "Media", .page = PageId::HdMedia, .tier = kTier}),
      recent_inner_(
          HdPushRow::Spec{.label = "Recent games", .page = PageId::HdRecentGames, .tier = kTier}
      ),
      cheats_inner_(HdPushRow::Spec{.label = "Cheats", .page = PageId::HdCheats, .tier = kTier}),
      reset_inner_(
          HdAskRow::Spec{
              .label = "Reset game",
              .body = kResetBody,
              .action = reset_action_,
              .confirm = in.ctx.launches.confirm,
              .tier = kTier
          }
      ),
      main_menu_inner_(
          HdAskRow::Spec{
              .label = "Return to main menu",
              .body = kMainMenuBody,
              .action = main_menu_action_,
              .confirm = in.ctx.launches.confirm,
              .tier = kTier
          }
      ),
      settings_inner_(
          HdPushRow::Spec{.label = "Settings", .page = PageId::HdSettings, .tier = kTier}
      ),
      core_settings_inner_(
          HdPushRow::Spec{
              .label = "Core settings",
              .page = table_settings_ ? PageId::HdTableSettings : PageId::HdCoreSettings,
              .arg = PageArg{proto::kRootSubmenu},
              .tier = kTier
          }
      ),
      volume_inner_(status_setting_row(StatusSetting::Volume, in.ctx)),
      has_volume_(volume_inner_ != nullptr),
      media_row_(media_inner_, has_media_, icon_of(RootRow::Media)),
      recent_row_(recent_inner_, has_recent_, icon_of(RootRow::Recent)),
      cheats_row_(cheats_inner_, cheats_, icon_of(RootRow::Cheats)),
      reset_row_(reset_inner_, reset_, icon_of(RootRow::Reset)),
      main_menu_row_(main_menu_inner_, main_menu_, icon_of(RootRow::MainMenu)),
      settings_row_(settings_inner_, always_, icon_of(RootRow::Settings)),
      core_settings_row_(core_settings_inner_, core_settings_, icon_of(RootRow::CoreSettings)),
      volume_row_(
          volume_inner_ ? *volume_inner_ : no_volume_,
          has_volume_,
          icon_of(RootRow::Volume)
      ) {
    TASTY_SEAT_BODY(HdRootPlan);
    walk_(in.items, in.env);
    refs_.reserve(std::size(kRootRows));
    for (const RootRowSpec& spec : kRootRows)
        refs_.push_back(row_for_(spec.row));

    if (has_reset_ && (!ctx_.ui_requests || !ctx_.launches.confirm))
        refusals_.add();
    if (!ctx_.route || !ctx_.launches.confirm)
        refusals_.add();
}

IRow& HdRootPlan::row_for_(RootRow row) noexcept {
    switch (row) {
        case RootRow::Resume:
            return resume_row_;
        case RootRow::SaveState:
            return save_state_;
        case RootRow::LoadState:
            return load_state_;
        case RootRow::Load:
            return load_row_;
        case RootRow::Media:
            return media_row_;
        case RootRow::Recent:
            return recent_row_;
        case RootRow::Cheats:
            return cheats_row_;
        case RootRow::Reset:
            return reset_row_;
        case RootRow::MainMenu:
            return main_menu_row_;
        case RootRow::Settings:
            return settings_row_;
        case RootRow::CoreSettings:
            return core_settings_row_;
        case RootRow::Volume:
            return volume_row_;
    }
    return settings_row_;
}

void HdRootPlan::walk_(const proto::ItemTable& table, const BuildEnv& env) {
    const bool walked = page0_.run(table, env, true, verbs_, facts_);
    const BuildEnv page0 = HdPage0Walk::page0_of(env);
    env_ = SlotPickHost::Env{page0};
    primary_ = std::nullopt;
    has_reset_ = has_cheats_ = has_settings_ = has_media_ = false;
    state_slot_pick_ = false;
    if (!walked)
        refusals_.add();
    if (walked) {
        const Placer& placer = page0_.placer();

        const GameSlot& slot = placer.game();
        const infra::OptRef<const OptionItem> pick = slot.disc_row() ? slot.disc_row() : slot.row();
        if (pick)
            primary_ = pick;
        for (const std::unique_ptr<OptionItem>& owned : page0_.model().items()) {
            const OptionItem& it = *owned;
            const Placement p = placer.of(it);
            has_reset_ = has_reset_ || p == Placement::ResetGame;
            const bool cheats_row = p == Placement::Cheats && it.page == proto::kRootSubmenu;
            has_cheats_ = has_cheats_ || (cheats_row && offered(it) && page0.cheats_available);
            has_settings_ = has_settings_ || (host_of(p) == PageId::HdCoreSettings && offered(it));
        }

        const std::optional<proto::SaveTrigger> save = proto::find_save_trigger(table);
        const bool save_memory = save && save->usable(table, page0.hdmask) && ctx_.ui_requests;
        has_media_ = placer.slots().size() > 1 || save_memory;
        const infra::OptRef<const OptionItem> slot_row = verbs_.slot
            ? page0_.option_on(*verbs_.slot)
            : infra::OptRef<const OptionItem>{};
        if (slot_row)
            state_slot_pick_ = slot_row->values.size() > 1;
    }
    if (primary_) {
        load_label_ = hd_label(primary_->label);
        if (load_label_.empty()) {
            const std::optional<proto::FileRowId> row = primary_->file_row();
            load_label_ = (row && row->kind == proto::FileRowKind::Mount) ? "Load disc"
                                                                          : "Load game";
        }
        if (!picks_) {
            picks_.emplace(
                env_,
                SlotPickHost::Borrows{
                    .asks = ctx_.ui_requests,
                    .browser = ctx_.launches.browser,
                    .recents = ctx_.recents,
                    .names = ctx_.names,
                    .info = ctx_.info,
                    .files = infra::OptRef<const svc::Vfs>{ctx_.files},
                    .starts = ctx_.slot_starts
                }
            );
        }
    }
    gate_();
}

void HdRootPlan::gate_() noexcept {
    resume_ = now_playing_.game_loaded() || !primary_;

    const bool cores_browser = ctx_.launches.browser.has_value() && ctx_.storage.has_value();
    has_recent_ = !recent_games_.empty() || cores_browser;
    cheats_ = resume_ && has_cheats_;
    reset_ = resume_ && has_reset_ && ctx_.ui_requests.has_value();
    core_settings_ = table_settings_ || has_settings_;
    main_menu_ = ctx_.route.has_value();

    facts_.savestate_live = ctx_.core.savestate_live();
}

const std::optional<proto::BitField>& HdRootPlan::trigger_(ConfigSlotsMode mode) const noexcept {
    return mode == ConfigSlotsMode::Save ? verbs_.save : verbs_.restore;
}

bool HdRootPlan::state_shown_(ConfigSlotsMode mode) const noexcept {
    return resume_
        && facts_.savestate_declared
        && facts_.savestate_live
        && trigger_(mode).has_value()
        && ctx_.ui_requests.has_value();
}

Transition HdRootPlan::state_select_(ConfigSlotsMode mode) {
    if (!state_shown_(mode))
        return Transition{};
    if (state_slot_pick_)
        return Transition::push(PageId::HdStateSlots, PageArg{mode});
    const std::optional<proto::ResetEdge> edge = page0_.trigger_edge(
        trigger_(mode),
        placement_of(mode)
    );
    const bool sent = edge
        && push_ask(ctx_.ui_requests,
                    app::UiRequest::ResetCore{
                        .edge = *edge,
                        .scope = app::CoreScope{env_.conf_gen}
                    });
    if (sent) {
        published_.add();
    } else {
        refusals_.add();
    }
    return Transition::close_all();
}

PageId HdRootPlan::id() const {
    TASTY_SEAT_BODY(HdRootPlan);
    return PageId::HdMenu;
}

PageFacts HdRootPlan::facts() const {
    TASTY_SEAT_BODY(HdRootPlan);
    PageFacts f{};
    f.allows_cfg_switch = true;
    f.front_page = true;
    return f;
}

std::string_view HdRootPlan::title() const {
    TASTY_SEAT_BODY(HdRootPlan);
    return "Menu";
}

std::span<const std::reference_wrapper<IRow>> HdRootPlan::rows() const {
    TASTY_SEAT_BODY(HdRootPlan);
    return refs_;
}

RowCount HdRootPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return RowCount{kPinned};
}

bool HdRootPlan::remembers_focus() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return false;
}

bool HdRootPlan::hub() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return true;
}

void HdRootPlan::refresh(const SystemFacts& facts, const SessionFacts& session) {
    TASTY_SEAT_BODY(HdRootPlan);
    (void)facts;
    (void)session;
    gate_();
}

infra::OptRef<IHdRewalk> HdRootPlan::rewalker() {
    TASTY_SEAT_BODY(HdRootPlan);
    return infra::OptRef<IHdRewalk>{static_cast<IHdRewalk&>(*this)};
}

void HdRootPlan::rewalk(const proto::ItemTable& table, const BuildEnv& env) {
    TASTY_SEAT_BODY(HdRootPlan);
    walk_(table, env);
}

infra::Tally HdRootPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return refusals_.sum(picks_ ? picks_->refusals() : infra::Tally{});
}

infra::Tally HdRootPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return published_.sum(picks_ ? picks_->commands_published() : infra::Tally{});
}

bool HdRootPlan::Iconed::shown() const {
    TASTY_SEAT_BODY(Iconed);
    return when_ && row_.shown();
}

std::optional<RowKey> HdRootPlan::Iconed::key() const {
    TASTY_SEAT_BODY(Iconed);
    return row_.key();
}

app::hd::PageDescription::Row HdRootPlan::Iconed::describe(const RowCx& cx) const {
    TASTY_SEAT_BODY(Iconed);
    app::hd::PageDescription::Row r = row_.describe(cx);
    if (r.icon == app::hd::IconId::None)
        r.icon = icon_;
    return r;
}

Transition HdRootPlan::Iconed::select(const RowCx& cx) {
    TASTY_SEAT_BODY(Iconed);
    return row_.select(cx);
}

Transition HdRootPlan::Iconed::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(Iconed);
    return row_.step(dir, cx);
}

bool HdRootPlan::LoadRow::shown() const {
    TASTY_SEAT_BODY(LoadRow);
    return plan_.primary_.has_value() && plan_.picks_.has_value();
}

app::hd::PageDescription::Row HdRootPlan::LoadRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(LoadRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    r.tier = kTier;
    const std::optional<proto::FileRowId> row = plan_.primary_ ? plan_.primary_->file_row()
                                                               : std::nullopt;
    r.icon = (row && row->kind == proto::FileRowKind::Mount) ? app::hd::IconId::Disc
                                                             : icon_of(RootRow::Load);
    (void)r.label.assign(plan_.load_label_);
    return r;
}

Transition HdRootPlan::LoadRow::select(const RowCx&) {
    TASTY_SEAT_BODY(LoadRow);
    if (!shown())
        return Transition{};
    return plan_.picks_->open(*plan_.primary_, true);
}

bool HdRootPlan::StateRow::shown() const {
    TASTY_SEAT_BODY(StateRow);
    return plan_.state_shown_(mode_);
}

app::hd::PageDescription::Row HdRootPlan::StateRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(StateRow);
    const bool save = mode_ == ConfigSlotsMode::Save;
    app::hd::PageDescription::Row r{};
    r.kind = plan_.state_slot_pick_ ? app::hd::PageDescription::RowKind::Submenu
                                    : app::hd::PageDescription::RowKind::Action;
    r.tier = kTier;
    r.icon = icon_of(save ? RootRow::SaveState : RootRow::LoadState);
    (void)r.label.assign(save ? "Save state" : "Load state");
    return r;
}

Transition HdRootPlan::StateRow::select(const RowCx&) {
    TASTY_SEAT_BODY(StateRow);
    return plan_.state_select_(mode_);
}

Transition HdRootPlan::ResetAction::on_yes() {
    TASTY_SEAT_BODY(ResetAction);
    return plan_.reset_yes_();
}

Transition HdRootPlan::MainMenuAction::on_yes() {
    TASTY_SEAT_BODY(MainMenuAction);
    return plan_.main_menu_yes_();
}

Transition HdRootPlan::reset_yes_() {
    const proto::ResetEdge edge = proto::ResetEdge::osd_toggle(proto::kResetBit, false);
    const app::UiRequest::ResetCore ask{.edge = edge, .scope = app::CoreScope{env_.conf_gen}};
    if (!has_reset_ || !push_ask(ctx_.ui_requests, ask)) {
        refusals_.add();
    } else {
        published_.add();
    }
    return Transition::close_all();
}

Transition HdRootPlan::main_menu_yes_() {

    if (ctx_.settings && !ctx_.settings->edits_sent_first()) {
        refusals_.add();
        return Transition{};
    }
    const app::CmdVerb::LoadCore menu{app::kFrontEndImage, app::CmdVerb::RbfOrMra::Rbf};
    if (!ctx_.route || !ctx_.route->on(menu)) {
        refusals_.add();
    } else {
        published_.add();
    }
    return Transition::close_all();
}

}
