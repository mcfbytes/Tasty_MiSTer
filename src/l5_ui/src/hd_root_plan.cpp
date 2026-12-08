// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_root_plan.h"

#include <array>
#include <memory>

#include "app/cmd_verb_sink.h"
#include "app/bitstream_resolve.h"
#include "app/recents/recent_games.h"
#include "app/session_identity.h"
#include "app/ui_request.h"
#include "ui/core_verbs.h"
#include "ui/hd_label.h"
#include "ui/hd_plan_inputs.h"
#include "ui/now_playing.h"
#include "ui/option_item.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/settings/settings_port.h"
#include "ui/place_facts.h"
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

}

HdRootPlan::HdRootPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      now_playing_(in.now_playing),
      recent_games_(in.recent_games),
      verbs_(in.verbs),
      table_settings_(in.classic == PageId::CoreSettings),
      env_(in.env),
      resume_row_(HdCloseRow::Spec{.label = "Resume", .tier = kTier}),
      media_row_(HdPushRow::Spec{.label = "Media", .page = PageId::HdMedia, .tier = kTier}),
      recent_row_(
          HdPushRow::Spec{.label = "Recent games", .page = PageId::HdRecentGames, .tier = kTier}
      ),
      cheats_row_(HdPushRow::Spec{.label = "Cheats", .page = PageId::Cheats, .tier = kTier}),
      reset_row_(
          HdAskRow::Spec{
              .label = "Reset game",
              .body = kResetBody,
              .action = reset_action_,
              .confirm = in.ctx.launches.confirm,
              .tier = kTier
          }
      ),
      core_settings_row_(
          HdPushRow::Spec{
              .label = "Core settings",
              .page = table_settings_ ? PageId::CoreSettings : PageId::HdCoreSettings,
              .tier = kTier
          }
      ),
      settings_row_(
          HdPushRow::Spec{.label = "Settings", .page = PageId::HdSettings, .tier = kTier}
      ),
      main_menu_row_(
          HdAskRow::Spec{
              .label = "Return to main menu",
              .body = kMainMenuBody,
              .action = main_menu_action_,
              .confirm = in.ctx.launches.confirm,
              .tier = kTier
          }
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
            return resume_gate_;
        case RootRow::Load:
            return load_row_;
        case RootRow::Media:
            return media_gate_;
        case RootRow::Recent:
            return recent_gate_;
        case RootRow::Cheats:
            return cheats_gate_;
        case RootRow::Reset:
            return reset_gate_;
        case RootRow::Separator:
            return separator_;
        case RootRow::CoreSettings:
            return core_settings_gate_;
        case RootRow::Settings:
            return settings_row_;
        case RootRow::MainMenu:
            return main_menu_gate_;
    }
    return separator_;
}

void HdRootPlan::walk_(const proto::ItemTable& table, const BuildEnv& env) {
    const bool walked = page0_.run(table, env, true, verbs_);
    const BuildEnv page0 = HdPage0Walk::page0_of(env);
    env_ = SlotPickHost::Env{page0};
    primary_ = std::nullopt;
    has_reset_ = has_cheats_ = has_settings_ = has_media_ = false;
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
            has_cheats_ = has_cheats_
                || (host_of(p) == PageId::Cheats
                    && it.page == proto::kRootSubmenu
                    && offered(it)
                    && page0.cheats_available);
            has_settings_ = has_settings_ || (host_of(p) == PageId::HdCoreSettings && offered(it));
        }

        has_media_ = placer.slots().size() > 1;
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
                    .files = ctx_.files
                }
            );
        }
    }
    gate_();
}

void HdRootPlan::gate_() noexcept {
    resume_ = now_playing_.game_loaded() || !primary_;
    has_recent_ = !recent_games_.empty();
    cheats_ = resume_ && has_cheats_;
    reset_ = resume_ && has_reset_ && ctx_.ui_requests.has_value();
    core_settings_ = table_settings_ || has_settings_;
    main_menu_ = ctx_.route.has_value();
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

std::uint32_t HdRootPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdRootPlan);
    return published_ + (picks_ ? picks_->commands_published() : 0u);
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
    (void)r.label.assign(plan_.load_label_);
    return r;
}

Transition HdRootPlan::LoadRow::select(const RowCx&) {
    TASTY_SEAT_BODY(LoadRow);
    if (!shown())
        return Transition{};
    return plan_.picks_->open(*plan_.primary_, true);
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
        ++published_;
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
        ++published_;
    }
    return Transition::close_all();
}

}
