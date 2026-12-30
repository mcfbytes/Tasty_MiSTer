// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/opt_ref.h"
#include "ui/hd_rows/hd_ask_of.h"
#include "ui/hd_root_plan.h"

#include <array>
#include <memory>

#include "app/cmd_verb_sink.h"
#include "app/front_end_image.h"
#include "app/recents/recent_games.h"
#include "app/session_identity.h"
#include "app/ui_request.h"
#include "cores/host_policy.h"
#include "proto/save_trigger.h"
#include "app/browse_source.h"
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

std::string load_label(std::string_view own, std::optional<proto::FileRowId> row) {
    std::string label = hd_label(own);
    if (!label.empty())
        return label;
    return (row && row->kind == proto::FileRowKind::Mount) ? "Load disc" : "Load game";
}

Placement placement_of(ConfigSlotsMode mode) noexcept {
    return mode == ConfigSlotsMode::Save ? Placement::SaveState : Placement::LoadState;
}

}

HdRootState::HdRootState(const HdPlanInputs& in)
    : table_settings_(in.classic == PageId::CoreSettings),
      facts_(in.facts),
      env_(in.env) {
    TASTY_SEAT_BODY(HdRootState);
}

HdRootPlan::HdRootPlan(const HdPlanInputs& in) : HdRowPlan<HdRootState>(in) {
    TASTY_SEAT_BODY(HdRootPlan);
    std::unique_ptr<IRow> volume = status_setting_row(StatusSetting::Volume, in.at.ctx);
    state_.has_volume_ = volume != nullptr;
    state_.walk_(in.at.menu.items, in.env, in.at);
    for (const HdRootState::RootRowSpec& spec : HdRootState::kRootRows)
        add_root_row_(spec.row, in, volume);
    if (state_.has_reset_ && (!in.at.ctx.ui_requests || !in.at.ctx.launches.confirm))
        state_.refusals_.add();
    if (!in.at.ctx.route || !in.at.ctx.launches.confirm)
        state_.refusals_.add();
}

void HdRootPlan::add_root_row_(RootRow row, const HdPlanInputs& in, std::unique_ptr<IRow>& volume) {
    TASTY_SEAT_BODY(HdRootPlan);
    using Gate = HdRootState::Gate;
    const bool confirm = in.at.ctx.launches.confirm.has_value();

    const auto gated = [row](HdRowList<HdRootState>::Entry& e, std::optional<Gate> gate) {
        e.gate = gate;
        e.icon = HdRootState::icon_of(row);
    };
    const auto push_row = [](std::string_view label, PageId page) {
        return std::make_unique<HdPushRow>(
            HdPushRow::Spec{.label = label, .page = page, .tier = HdRootState::kTier}
        );
    };
    switch (row) {
        case RootRow::Resume:
            gated(
                list_.add(
                    std::make_unique<HdCloseRow>(HdCloseRow::Spec{.label = "Resume", .tier = kTier})
                ),
                Gate::Resume
            );
            break;
        case RootRow::SaveState:
            list_.add(std::make_unique<HdRootState::StateRow>(ConfigSlotsMode::Save));
            break;
        case RootRow::LoadState:
            list_.add(std::make_unique<HdRootState::StateRow>(ConfigSlotsMode::Load));
            break;
        case RootRow::GameFile:
            list_.add(
                std::make_unique<HdRootState::LoadRow>(
                    HdRootState::PickSlot::GameFile,
                    HdRootState::icon_of(RootRow::GameFile)
                )
            );
            break;
        case RootRow::Load:
            list_.add(
                std::make_unique<HdRootState::LoadRow>(
                    HdRootState::PickSlot::Primary,
                    HdRootState::icon_of(RootRow::Load)
                )
            );
            break;
        case RootRow::Media:
            gated(list_.add(push_row("Media", PageId::HdMedia)), Gate::Media);
            break;
        case RootRow::Recent:
            gated(list_.add(push_row("Recent games", PageId::HdRecentGames)), Gate::Recent);
            break;
        case RootRow::Cheats:
            gated(list_.add(push_row("Cheats", PageId::HdCheats)), Gate::Cheats);
            break;
        case RootRow::Reset:
            gated(
                list_.add(
                    std::make_unique<HdAskOf<HdRootState, HdRootState::ResetAction>>(HdAskRow::Spec{
                        .label = "Reset game",
                        .body = kResetBody,
                        .offered = confirm,
                        .tier = kTier
                    })
                ),
                Gate::Reset
            );
            break;
        case RootRow::MainMenu:
            gated(
                list_.add(
                    std::make_unique<HdAskOf<HdRootState, HdRootState::MainMenuAction>>(
                        HdAskRow::Spec{
                            .label = "Return to main menu",
                            .body = kMainMenuBody,
                            .offered = confirm,
                            .tier = kTier
                        }
                    )
                ),
                Gate::MainMenu
            );
            break;
        case RootRow::Settings:
            gated(list_.add(push_row("Settings", PageId::HdSettings)), std::nullopt);
            break;
        case RootRow::CoreSettings: {
            const PageId page = state_.table_settings_ ? PageId::HdTableSettings
                                                       : PageId::HdCoreSettings;
            gated(
                list_.add(
                    std::make_unique<HdPushRow>(HdPushRow::Spec{
                        .label = "Core settings",
                        .page = page,
                        .arg = PageArg{proto::kRootSubmenu},
                        .tier = kTier
                    })
                ),
                Gate::CoreSettings
            );
            break;
        }
        case RootRow::Volume:

            gated(
                list_.add(
                    volume ? std::move(volume)
                           : std::unique_ptr<IRow>{std::make_unique<HdSeparatorRow>()}
                ),
                Gate::Volume
            );
            break;
    }
}

bool HdRootState::open(Gate gate) const noexcept {
    TASTY_SEAT_BODY(HdRootState);
    switch (gate) {
        case Gate::Resume:
            return resume_;
        case Gate::Media:
            return has_media_;
        case Gate::Recent:
            return has_recent_;
        case Gate::Cheats:
            return cheats_;
        case Gate::Reset:
            return reset_;
        case Gate::MainMenu:
            return main_menu_;
        case Gate::CoreSettings:
            return core_settings_;
        case Gate::Volume:
            return has_volume_;
    }
    return false;
}

void HdRootState::walk_(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    const bool walked = page0_.run(table, env, true, facts_, at);
    const BuildEnv page0 = HdPage0Walk::page0_of(env);
    env_ = SlotPickHost::Env{page0};
    primary_ = Pick{};
    game_file_ = Pick{};
    has_reset_ = has_cheats_ = has_settings_ = has_media_ = false;
    state_slot_pick_ = false;
    if (!walked)
        refusals_.add();
    if (walked) {
        const Placer& placer = page0_.placer();

        const GameSlot& slot = placer.game();
        primary_.item = slot.disc_row() ? slot.disc_row() : slot.row();
        const std::optional<proto::IoIndex> games = cores::policy_of(env.host).game_file_row;
        if (games && slot.disc_row() && fits_game_row_(at.view()))
            game_file_.item = page0_.slot_row(proto::FileRowId::file(*games));
        for (const std::unique_ptr<OptionItem>& owned : page0_.model().items()) {
            const OptionItem& it = *owned;
            const Placement p = placer.of(it);
            has_reset_ = has_reset_ || p == Placement::ResetGame;
            const bool cheats_row = p == Placement::Cheats && it.page == proto::kRootSubmenu;
            has_cheats_ = has_cheats_ || (cheats_row && offered(it) && page0.cheats_available);
            has_settings_ = has_settings_ || (host_of(p) == PageId::HdCoreSettings && offered(it));
        }

        const std::optional<proto::SaveTrigger> save = proto::find_save_trigger(table);
        const bool save_memory = save && save->usable(table, page0.hdmask) && at.ctx.ui_requests;
        has_media_ = placer.slots().size() > 1 || save_memory;
        const infra::OptRef<const OptionItem> slot_row = at.menu.verbs.slot
            ? page0_.option_on(*at.menu.verbs.slot)
            : infra::OptRef<const OptionItem>{};
        if (slot_row)
            state_slot_pick_ = slot_row->values.size() > 1;
    }
    if (game_file_.item)
        game_file_.label = load_label(game_file_.item->label, game_file_.item->file_row());
    if (primary_.item) {
        primary_.label = load_label(primary_.item->label, primary_.item->file_row());
        if (picks_) {
            picks_->follow(env_);
        } else {
            picks_.emplace(env_, at.ctx.files);
        }
    }
    gate_(at);
}

bool HdRootState::fits_game_row_(const PageView& at) const noexcept {
    const CoreVerbs& verbs = at.menu.verbs;
    return !(facts_.savestate_declared && verbs.save.has_value() && verbs.restore.has_value());
}

void HdRootState::gate_(PageCall& at) noexcept {
    resume_ = at.menu.now_playing.game_loaded() || !primary_.item;

    const bool cores_browser = at.ctx.launches.browser.has_value() && at.ctx.storage.has_value();
    has_recent_ = !at.menu.recent_games.empty() || cores_browser;
    cheats_ = resume_ && has_cheats_;
    reset_ = resume_ && has_reset_ && at.ctx.ui_requests.has_value();
    core_settings_ = table_settings_ || has_settings_;
    main_menu_ = at.ctx.route.has_value();

    facts_.savestate_live = at.ctx.core.savestate_live();
}

const std::optional<proto::BitField>& HdRootState::trigger_(
    ConfigSlotsMode mode,
    const PageView& at
) const noexcept {
    return mode == ConfigSlotsMode::Save ? at.menu.verbs.save : at.menu.verbs.restore;
}

bool HdRootState::state_shown_(ConfigSlotsMode mode, const PageView& at) const noexcept {
    return resume_
        && facts_.savestate_declared
        && facts_.savestate_live
        && trigger_(mode, at).has_value()
        && at.ctx.ui_requests.has_value();
}

Transition HdRootState::state_select_(ConfigSlotsMode mode, PageCall& at) {
    if (!state_shown_(mode, at.view()))
        return Transition{};
    if (state_slot_pick_)
        return Transition::push(PageId::HdStateSlots, PageArg{mode});
    const std::optional<proto::ResetEdge> edge = page0_.trigger_edge(
        trigger_(mode, at.view()),
        placement_of(mode),
        at
    );
    const bool sent = edge
        && push_ask(at.ctx.ui_requests,
                    app::UiRequest::ResetCore{
                        .edge = *edge,
                        .scope = app::CoreScope{env_.conf_gen}
                    });
    if (!sent)
        refusals_.add();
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

RowCount HdRootPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return RowCount{HdRootState::kPinned};
}

bool HdRootPlan::remembers_focus() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return false;
}

bool HdRootPlan::hub() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return true;
}

void HdRootPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdRootPlan);
    state_.gate_(at);
}

infra::OptRef<IHdRewalk> HdRootPlan::rewalker() {
    TASTY_SEAT_BODY(HdRootPlan);
    return infra::OptRef<IHdRewalk>{static_cast<IHdRewalk&>(*this)};
}

void HdRootPlan::rewalk(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    TASTY_SEAT_BODY(HdRootPlan);
    state_.walk_(table, env, at);
}

infra::Tally HdRootPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return state_.refusals_.sum(state_.picks_ ? state_.picks_->refusals() : infra::Tally{});
}

bool HdRootState::LoadRow::shown(const HdRootState& s, const RowView&) const {
    TASTY_SEAT_BODY(LoadRow);
    return s.pick_of_(slot_).item.has_value() && s.picks_.has_value();
}

app::hd::PageDescription::Row HdRootState::LoadRow::describe(
    const HdRootState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(LoadRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    r.tier = kTier;
    const std::optional<proto::FileRowId> row = s.pick_of_(slot_).item
        ? s.pick_of_(slot_).item->file_row()
        : std::nullopt;
    r.icon = (row && row->kind == proto::FileRowKind::Mount) ? app::hd::IconId::Disc : file_icon_;
    (void)r.label.assign(s.pick_of_(slot_).label);
    return r;
}

Transition HdRootState::LoadRow::select(HdRootState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(LoadRow);
    if (!shown(s, cx.view()))
        return Transition{};
    return s.picks_
        ->open(*s.pick_of_(slot_).item, SlotPickHost::Browse{.offer_recent = true}, cx.at);
}

bool HdRootState::StateRow::shown(const HdRootState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(StateRow);
    return s.state_shown_(mode_, cx.at);
}

app::hd::PageDescription::Row HdRootState::StateRow::describe(
    const HdRootState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(StateRow);
    const bool save = mode_ == ConfigSlotsMode::Save;
    app::hd::PageDescription::Row r{};
    r.kind = s.state_slot_pick_ ? app::hd::PageDescription::RowKind::Submenu
                                : app::hd::PageDescription::RowKind::Action;
    r.tier = kTier;
    r.icon = icon_of(save ? RootRow::SaveState : RootRow::LoadState);
    (void)r.label.assign(save ? "Save state" : "Load state");
    return r;
}

Transition HdRootState::StateRow::select(HdRootState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(StateRow);
    return s.state_select_(mode_, cx.at);
}

Transition HdRootState::ResetAction::on_yes(HdRootState& s, PageCall& at) {
    TASTY_SEAT_BODY(ResetAction);
    return s.reset_yes_(at);
}

Transition HdRootState::MainMenuAction::on_yes(HdRootState& s, PageCall& at) {
    TASTY_SEAT_BODY(MainMenuAction);
    return s.main_menu_yes_(at);
}

Transition HdRootState::reset_yes_(PageCall& at) {
    const proto::ResetEdge edge = proto::ResetEdge::osd_toggle(proto::kResetBit, false);
    const app::UiRequest::ResetCore ask{.edge = edge, .scope = app::CoreScope{env_.conf_gen}};
    if (!has_reset_ || !push_ask(at.ctx.ui_requests, ask))
        refusals_.add();
    return Transition::close_all();
}

Transition HdRootState::main_menu_yes_(PageCall& at) {

    if (at.ctx.settings && !at.ctx.settings->edits_sent_first()) {
        refusals_.add();
        return Transition{};
    }
    const app::CmdVerb::LoadCore menu{app::kFrontEndImage, app::CmdVerb::RbfOrMra::Rbf};
    if (!at.ctx.route || !at.ctx.route->on(menu))
        refusals_.add();
    return Transition::close_all();
}

std::optional<Transition> HdRootPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdRootPlan);
    return state_.picks_ ? state_.picks_->answer(answer, at) : std::nullopt;
}

}
