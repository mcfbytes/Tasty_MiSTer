// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/settings_plan.h"

#include <algorithm>
#include <array>
#include <compare>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "app/audio_pump.h"
#include "app/card_check.h"
#include "app/front_end_image.h"
#include "app/cmd_verb_sink.h"
#include "app/hd/row_marks.h"
#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "app/ui_request.h"
#include "app/xml_kind.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "infra/saturating.h"
#include "svc/config/ini_edit.h"
#include "svc/config/ini_scope.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_traits.h"
#include "svc/config/unwired_value.h"
#include "ui/confirm_launch.h"
#include "ui/free_space.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_home.h"
#include "ui/hd_rows/hd_ask_of.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/pair_start.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/now_playing.h"
#include "ui/page_ask.h"
#include "ui/script_launch.h"
#include "ui/script_request.h"
#include "ui/menu_lock.h"
#include "ui/missing_tool.h"
#include "ui/page_context.h"
#include "ui/row_cx.h"
#include "ui/settings/help_docs_row.h"
#include "ui/settings/setting_jump_row.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_row.h"
#include "ui/settings/setting_search.h"
#include "ui/settings/setting_words.h"
#include "ui/settings/recent_edits.h"
#include "ui/settings/settings_port.h"
#include "ui/settings/status_setting_rows.h"
#include "ui/settings/system_report_row.h"
#include "ui/status_port.h"
#include "ui/still_running.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::array<std::string_view, 1> kRebootBody{"Reboot MiSTer?"};
constexpr std::array<std::string_view, 1> kReloadBody{"Load the running core again?"};
constexpr std::array<std::string_view, 2> kMainMenuBody{
    "Close the game and return",
    "to the main menu?"
};
constexpr std::array<std::string_view, 2> kUseUsbBody{
    "Use the USB drive as storage?",
    "Closes any game and restarts MiSTer."
};
constexpr std::array<std::string_view, 2> kUseSdBody{
    "Use the SD card as storage?",
    "Closes any game and restarts MiSTer."
};
constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr RowIndex kYes{0};
constexpr RowIndex kOnNo{1};

constexpr std::string_view kReloadHelp = "Loads the running core again from its file.";
constexpr std::string_view kRestartMenuHelp = "Not implemented yet. Use Reboot instead.";
constexpr std::string_view kRebootHelp = "Restarts the whole box, as a power cycle does.";
constexpr std::string_view kMainMenuHelp = "Closes the game and loads the Menu core.";
constexpr std::string_view
    kStorageHelp = "The drive that holds the games and cores. Changing it restarts MiSTer.";
constexpr std::string_view kBootSwitchesHelp = "Set by files on the card. Read-only here.";
constexpr std::string_view kLockNowHelp = "Locks the menu until the unlock sequence is entered.";
constexpr std::string_view
    kLinuxConsoleHelp = "A shell on the Linux console. Needs the console view (fb_terminal) on.";
constexpr std::string_view kCheckStorageHelp = "Check the SD card for errors.";
constexpr std::string_view kNoCheckTool = "No check tool";
constexpr std::string_view kSdWord = "SD card";
constexpr std::string_view kUsbWord = "USB drive";
constexpr std::string_view kMoreLabel = "More settings";
constexpr std::string_view kNextLabel = "Next page";
constexpr std::string_view kAddOverrideLabel = "Add an override";
constexpr std::string_view kRemoveOverrideLabel = "Remove override";
constexpr std::string_view kPickTitle = "Add an override";
constexpr std::string_view kNoCoreLabel = "Needs a running game core";
constexpr std::array<std::string_view, 3> kScopeBody{
    "This setting is set for this core.",
    "Change it for this core only,",
    "or for every core?"
};
constexpr std::array<std::string_view, 2> kScopeChoices{
    "Change for this core",
    "Change for every core"
};
constexpr RowIndex kThisCore{0};
constexpr std::string_view kSearchLabel = "Search: ";
constexpr std::string_view kNoHitsLabel = "No settings match";
constexpr std::string_view kTooShortLabel = "Type two letters or more";
constexpr std::string_view kNothingChangedLabel = "Nothing has changed yet";
constexpr std::string_view kRecentHeader = "Recent edits";
constexpr std::string_view kDiffersHeader = "Differs from the default";
constexpr std::string_view kUnsavedHeader = "Not saved";
constexpr std::string_view kUndoWord = "Undo";
constexpr std::array<std::string_view, 2> kChangedBody{
    "Put it back to its default,",
    "or go to where it is set?"
};
constexpr std::array<std::string_view, 2> kChangedChoices{"Reset to default", "Go to setting"};
constexpr RowIndex kResetChoice{0};
constexpr RowIndex kGoChoice{1};

struct LabelOrder {
    svc::SettingId id = svc::SettingId::kCount;

    friend std::weak_ordering operator<=>(LabelOrder a, LabelOrder b) noexcept {
        const std::weak_ordering order = infra::icompare(
            words_of(a.id).label,
            words_of(b.id).label
        );
        if (order != std::weak_ordering::equivalent)
            return order;
        return a.id <=> b.id;
    }

    friend bool operator==(LabelOrder a, LabelOrder b) noexcept { return a.id == b.id; }
};

bool offers_override(svc::SettingId id) noexcept {
    const SettingPlacement& place = placement_of(id);
    const bool own_row = place.widget != SettingWidget::NoRow
        && place.shares_row_with == svc::SettingId::kCount;
    return own_row && svc::traits_of(id).scopes != svc::ScopeRule::GlobalOnly;
}

bool has_own_row(svc::SettingId id) noexcept {
    const SettingPlacement& place = placement_of(id);
    return place.widget != SettingWidget::NoRow && place.shares_row_with == svc::SettingId::kCount;
}

bool answered_badly(svc::SettingVerdict v) noexcept {
    return v != svc::SettingVerdict::Written
        && v != svc::SettingVerdict::WrittenShadowed
        && v != svc::SettingVerdict::Unchanged
        && v != svc::SettingVerdict::kCount;
}

constexpr bool is_per_core_by_nature(svc::SettingId id) noexcept {
    return id == svc::SettingId::Main || id == svc::SettingId::Waitmount;
}

constexpr bool edits_in_place(SettingWidget widget) noexcept {
    switch (widget) {
        case SettingWidget::Toggle:
        case SettingWidget::Choice:
        case SettingWidget::Stepper:
        case SettingWidget::DecimalStepper:
            return true;
        case SettingWidget::NoRow:
        case SettingWidget::Pair:
        case SettingWidget::Structured:
        case SettingWidget::ListEditor:
        case SettingWidget::DevicePick:
        case SettingWidget::SequenceCapture:
        case SettingWidget::FilePick:
        case SettingWidget::CorePick:
        case SettingWidget::TextEntry:
            return false;
    }
    return false;
}

std::string_view bare_section(std::string_view header) noexcept {
    if (header.starts_with('['))
        header.remove_prefix(1);
    if (header.ends_with(']'))
        header.remove_suffix(1);
    return header;
}

template <class Keep>
std::vector<svc::SettingId> keys_by_label(Keep keep) {
    std::vector<svc::SettingId> keys;
    for (const SettingWords& w : kSettingWords)
        if (!is_per_core_by_nature(w.id) && keep(w.id))
            keys.push_back(w.id);
    std::ranges::sort(keys, std::ranges::less{}, [](svc::SettingId id) { return LabelOrder{id}; });
    return keys;
}

}

std::unique_ptr<IRow> settings_row_for(const SettingLayoutRow& r) {
    switch (r.kind) {
        case SettingLayoutRow::Kind::Key:
            if (placement_of(r.key).widget == SettingWidget::NoRow)
                return nullptr;
            return std::make_unique<SettingRow>(r.key);
        case SettingLayoutRow::Kind::Group:
            return std::make_unique<SettingGroupRow>(r.sub);
        case SettingLayoutRow::Kind::Page: {
            HdPushRow::Spec spec{.label = r.label, .page = r.page, .icon = r.icon};
            if (r.page == PageId::BtPair)
                spec.arg = PageArg{PairStart::AutoFirst};

            if (page_takes(r.page) == PageArg::Kind::Device)
                spec.arg = PageArg{svc::KeyHash{}};
            return std::make_unique<HdPushRow>(spec);
        }
        case SettingLayoutRow::Kind::Header:
            return std::make_unique<HdHeaderRow>(r.label);
        case SettingLayoutRow::Kind::Separator:
            return std::make_unique<HdSeparatorRow>();
        case SettingLayoutRow::Kind::Verb:
        case SettingLayoutRow::Kind::View:
        case SettingLayoutRow::Kind::Status:
            break;
    }
    return nullptr;
}

std::optional<proto::FileSize> games_free_space(const PageContext& ctx) {
    if (!ctx.status_port)
        return std::nullopt;
    const std::optional<app::HostVitals>& vitals = ctx.status_port->vitals();
    if (!vitals)
        return std::nullopt;
    for (const std::optional<app::VitalsMount>& m : vitals->mounts)
        if (m && m->holds_games && m->space)
            return m->space->free;
    return std::nullopt;
}

SettingQuery settings_query_of(SettingGroup group, SettingTier tier) noexcept {
    if (group == SettingGroup::SystemAlphabetical)
        return SettingQuery{SettingQuery::Alphabetical{}};
    if (group == SettingGroup::SystemUnwired)
        return SettingQuery{SettingQuery::Unwired{}};
    if (group == SettingGroup::CoreOverrides)
        return SettingQuery{SettingQuery::CoreOverrides{}};
    if (group == SettingGroup::Find)
        return SettingQuery{SettingQuery::Matching{}};
    if (group == SettingGroup::Changed)
        return SettingQuery{SettingQuery::Changed{}};
    return SettingQuery{SettingQuery::ByGroup{.group = group, .tier = tier}};
}

std::vector<svc::SettingId> settings_differing(const SettingAccess& access, const PageView& at) {
    std::vector<svc::SettingId> keys;
    if (!access.present(at))
        return keys;
    for (const SettingWords& w : kSettingWords) {
        if (!has_own_row(w.id) || !svc::is_wired(w.id))
            continue;
        if (access.current(w.id, at) != access.built_in(w.id))
            keys.push_back(w.id);
    }
    std::ranges::sort(keys, std::ranges::less{}, [](svc::SettingId id) { return LabelOrder{id}; });
    return keys;
}

namespace {

constexpr bool kAnythingUnwired = !svc::kUnwiredValues.empty()
    || std::ranges::any_of(svc::kSettingTraits, [](const svc::SettingTraits& t) {
           return t.wired == svc::Wired::No;
       });

}

bool SettingGroupRow::shown(const RowView&) const {
    TASTY_SEAT_BODY(SettingGroupRow);
    if (group_ == SettingGroup::SystemUnwired && !kAnythingUnwired)
        return false;
    return group_info(group_).drawn != SettingGroupInfo::Drawn::Unbuilt;
}

std::optional<RowKey> SettingGroupRow::key() const {
    TASTY_SEAT_BODY(SettingGroupRow);
    const SettingGroupInfo& info = group_info(group_);
    if (info.drawn == SettingGroupInfo::Drawn::Plan)
        return push_row_key(info.page);
    return push_row_key(PageId::HdSettingsGroup, group_);
}

Row SettingGroupRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(SettingGroupRow);
    const SettingGroupInfo& info = group_info(group_);
    Row r{};
    r.kind = RowKind::Submenu;
    r.icon = info.icon;
    r.value = value_;
    (void)r.label.assign(info.title);
    return r;
}

Transition SettingGroupRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SettingGroupRow);
    const SettingGroupInfo& info = group_info(group_);
    switch (info.drawn) {
        case SettingGroupInfo::Drawn::Plan:
            return Transition::push(info.page);
        case SettingGroupInfo::Drawn::Generic:
            return Transition::push(
                PageId::HdSettingsGroup,
                PageArg{settings_query_of(group_, SettingTier::Everyday)}
            );
        case SettingGroupInfo::Drawn::Unbuilt:
            break;
    }
    return Transition{};
}

SettingsState::SettingsState(const HdPlanInputs& in, const SettingQuery& query)
    : query_(query),
      scripts_entry_(in.at.ctx.session),
      core_running_(in.at.ctx.session.core_loaded),
      offers_scripts_(in.at.ctx.session.offers_scripts()) {
    TASTY_SEAT_BODY(SettingsState);
}

SettingsPlan::SettingsPlan(const HdPlanInputs& in, const SettingQuery& query)
    : HdRowPlan<SettingsState>(in, query) {
    TASTY_SEAT_BODY(SettingsPlan);
    state_.can_reload_ = state_.reload_known_(in.at.view());
    state_.in_game_ = in.at.ctx.session.core_loaded && !in.at.ctx.session.front_end;
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&state_.query_.arm)) {
        if (g->group == SettingGroup::SystemAlphabetical) {
            state_.query_ = SettingQuery{SettingQuery::Alphabetical{}};
        } else if (g->group == SettingGroup::SystemUnwired) {
            state_.query_ = SettingQuery{SettingQuery::Unwired{}};
        } else if (g->group == SettingGroup::CoreOverrides) {
            state_.query_ = SettingQuery{SettingQuery::CoreOverrides{}};
        } else if (g->group == SettingGroup::Find) {
            state_.query_ = SettingQuery{SettingQuery::Matching{}};
        } else if (g->group == SettingGroup::Changed) {
            state_.query_ = SettingQuery{SettingQuery::Changed{}};
        }
    }
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&state_.query_.arm)) {
        build_group_(*g, in.at);
    } else if (const auto* a = std::get_if<SettingQuery::Alphabetical>(&state_.query_.arm)) {
        build_jumps_(false, a->page, in.at);
    } else if (const auto* u = std::get_if<SettingQuery::Unwired>(&state_.query_.arm)) {
        build_jumps_(true, u->page, in.at);
    } else if (std::holds_alternative<SettingQuery::CoreOverrides>(state_.query_.arm)) {
        state_.resolve_core_(in.at);
        build_overrides_(in.at);
    } else if (const auto* p = std::get_if<SettingQuery::OverridePick>(&state_.query_.arm)) {
        state_.resolve_core_(in.at);
        build_pick_(p->page);
    } else if (const auto* m = std::get_if<SettingQuery::Matching>(&state_.query_.arm)) {
        build_matching_(*m);
    } else if (const auto* c = std::get_if<SettingQuery::Changed>(&state_.query_.arm)) {
        state_.changed_seen_ = changed_entries_(in.at.view());
        build_changed_(c->page);
    }
}

bool SettingsState::open(Gate gate) const noexcept {
    TASTY_SEAT_BODY(SettingsState);
    switch (gate.kind) {
        case Gate::Kind::InGame:
            return in_game_;
        case Gate::Kind::CanReload:
            return can_reload_;
        case Gate::Kind::CoreRunning:
            return core_running_;
        case Gate::Kind::OffersScripts:
            return offers_scripts_;
        case Gate::Kind::CoreSets:
            return core_sets_[infra::ordinal(gate.id)];
    }
    return false;
}

template <class R>
SettingsPlan::Entry& SettingsPlan::add_gated_(std::unique_ptr<R> row, State::Gate gate) {
    Entry& entry = list_.add(std::move(row));
    entry.gate = gate;
    return entry;
}

SettingsPlan::Entry& SettingsPlan::add_laid_(
    const SettingLayoutRow& laid,
    std::unique_ptr<IRow> row
) {
    if (laid.gate == RowGate::InGame)
        return add_gated_(std::move(row), State::Gate{.kind = State::Gate::Kind::InGame});
    return list_.add(std::move(row));
}

bool SettingsState::reload_known_(const PageView& at) const noexcept {
    return core_running_ && !at.menu.now_playing.core_image().empty();
}

void SettingsPlan::build_group_(const SettingQuery::ByGroup& q, PageCall& at) {
    TASTY_SEAT_BODY(SettingsPlan);
    bool hidden = false;
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != q.group)
            continue;
        if (r.kind == SettingLayoutRow::Kind::Verb) {
            add_verb_(r, at);
            continue;
        }
        if (r.kind == SettingLayoutRow::Kind::View) {
            state_.shows_drives_ = state_.shows_drives_ || r.pane == StatusPane::Drives;
            list_.add(std::make_unique<State::ViewRow>(r));
            continue;
        }
        if (r.kind == SettingLayoutRow::Kind::Status) {
            if (std::unique_ptr<IRow> row = status_setting_row(r.status, at.ctx))
                add_laid_(r, std::move(row));
            continue;
        }

        if (r.kind == SettingLayoutRow::Kind::Key
            && r.key == svc::SettingId::VsyncAdjustMethod
            && at.ctx.settings
            && !at.ctx.settings->rate_board())
            continue;
        if (r.kind == SettingLayoutRow::Kind::Key
            && placement_of(r.key).tier != SettingTier::Everyday
            && placement_of(r.key).widget != SettingWidget::NoRow
            && q.tier == SettingTier::Everyday) {
            hidden = true;
            continue;
        }
        if (std::unique_ptr<IRow> row = settings_row_for(r))
            add_laid_(r, std::move(row));
    }
    if (hidden) {
        list_.add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kMoreLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{
                    SettingQuery{SettingQuery::ByGroup{.group = q.group, .tier = SettingTier::More}}
                }
            })
        );
    }

    if (state_.asks_ && !at.ctx.launches.confirm)
        state_.refusals_.add();
}

void SettingsPlan::add_verb_(const SettingLayoutRow& r, PageCall& at) {
    TASTY_SEAT_BODY(SettingsPlan);
    switch (r.verb) {
        case SettingVerb::Scripts:
            add_gated_(
                std::make_unique<State::ScriptsVerbRow>(r.label),
                State::Gate{.kind = State::Gate::Kind::OffersScripts}
            );
            break;
        case SettingVerb::Reboot:
            state_.asks_ = true;
            list_
                .add(
                    std::make_unique<HdAskOf<State, State::RebootAction>>(HdAskRow::Spec{
                        .label = r.label,
                        .body = kRebootBody,
                        .offered = at.ctx.launches.confirm.has_value()
                    })
                )
                .help = kRebootHelp;
            break;
        case SettingVerb::StorageDevice:
            state_.asks_ = true;
            list_.add(std::make_unique<State::StorageDeviceRow>(r.label)).help = kStorageHelp;
            break;
        case SettingVerb::CheckStorage:
            list_.add(std::make_unique<State::StorageCheckRow>(r.label)).help = app::checker_of(
                                                                                    at.ctx.sys.tools
                                                                                )
                    == app::CardChecker::None
                ? missing_tool_help(app::ImageTool::ExfatFsck)
                : kCheckStorageHelp;
            break;
        case SettingVerb::ReloadCore:
            state_.asks_ = true;
            add_gated_(
                std::make_unique<HdAskOf<State, State::LoadAction>>(
                    HdAskRow::Spec{
                        .label = r.label,
                        .body = kReloadBody,
                        .offered = at.ctx.launches.confirm.has_value()
                    },
                    State::LoadAction{State::LoadAction::Which::ReloadCore}
                ),
                State::Gate{.kind = State::Gate::Kind::CanReload}
            )
                .help = kReloadHelp;
            break;
        case SettingVerb::RestartMenu:
            list_.add(std::make_unique<State::NoteRow>(r)).help = kRestartMenuHelp;
            break;
        case SettingVerb::ReturnToMenu:
            state_.asks_ = true;
            add_gated_(
                std::make_unique<HdAskOf<State, State::LoadAction>>(
                    HdAskRow::Spec{
                        .label = r.label,
                        .body = kMainMenuBody,
                        .offered = at.ctx.launches.confirm.has_value()
                    },
                    State::LoadAction{State::LoadAction::Which::MainMenu}
                ),
                State::Gate{.kind = State::Gate::Kind::CoreRunning}
            )
                .help = kMainMenuHelp;
            break;
        case SettingVerb::BootSwitches:
            list_.add(std::make_unique<State::NoteRow>(r)).help = kBootSwitchesHelp;
            break;
        case SettingVerb::LockNow:
            list_.add(std::make_unique<State::NoteRow>(r)).help = kLockNowHelp;
            break;
        case SettingVerb::HelpDocs: {

            auto docs = std::make_unique<HelpDocsRow>(r.label, at.ctx);
            const std::string_view why = docs->why_greyed();
            Entry& entry = list_.add(std::move(docs));
            if (!why.empty())
                entry.help = why;
            break;
        }
        case SettingVerb::SystemReport:
            list_.add(std::make_unique<SystemReportRow>(r.label));
            break;
        case SettingVerb::LinuxConsole:
            list_.add(std::make_unique<State::NoteRow>(r)).help = at.ctx.sys.tools.has(
                                                                      app::ImageTool::Agetty
                                                                  )
                ? kLinuxConsoleHelp
                : missing_tool_help(app::ImageTool::Agetty);
            break;
        case SettingVerb::kCount:
            break;
    }
}

void SettingsPlan::build_jumps_(bool unwired_only, SettingQuery::ListPage page, PageCall& at) {
    TASTY_SEAT_BODY(SettingsPlan);
    std::array<svc::SettingId, svc::kSettingCount> keys{};
    std::size_t count = 0;
    for (const SettingWords& w : kSettingWords) {
        if (setting_home_of(w.id) == svc::SettingId::kCount)
            continue;
        if (unwired_only
            && svc::is_wired(w.id)
            && !state_.access_.shown(w.id, at.view())
                    .marks.has(app::hd::RowMarks::Mark::NotImplemented))
            continue;
        keys[count++] = w.id;
    }
    std::ranges::sort(
        keys.begin(),
        keys.begin() + count,
        std::ranges::less{},
        [](svc::SettingId id) { return LabelOrder{id}; }
    );
    const std::span<const svc::SettingId> listed{keys.data(), count};
    for (const svc::SettingId id : page.rows_of(listed))
        list_.add(std::make_unique<SettingJumpRow>(id));
    if (page.continues(listed)) {
        const SettingQuery::ListPage next = page.next();
        const SettingQuery more = unwired_only ? SettingQuery{SettingQuery::Unwired{next}}
                                               : SettingQuery{SettingQuery::Alphabetical{next}};
        list_.add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kNextLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{more}
            })
        );
    }
}

void SettingsPlan::build_matching_(const SettingQuery::Matching& q) {
    TASTY_SEAT_BODY(SettingsPlan);
    list_.add(std::make_unique<State::SearchRow>(q.text));
    const std::vector<SettingSearch::Hit> hits = SettingSearch::matching(q.text.view());
    if (hits.empty()) {
        const bool short_text = SettingSearch::too_short(q.text.view());
        list_.add(
            std::make_unique<HdValueRow>(
                HdValueRow::Spec{.label = short_text ? kTooShortLabel : kNoHitsLabel, .value = {}}
            )
        );
        return;
    }
    const std::span<const SettingSearch::Hit> listed{hits};
    for (const SettingSearch::Hit& hit : q.page.rows_of(listed)) {
        Entry& entry = hit.status != StatusSetting::kCount
            ? list_.add(std::make_unique<SettingJumpRow>(hit.status))
            : list_.add(std::make_unique<SettingJumpRow>(hit.id, SettingJumpRow::Shows::Path));
        if (!state_.first_hit_)
            state_.first_hit_ = entry.free->key();
    }
    if (q.page.continues(listed)) {
        list_.add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kNextLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{
                    SettingQuery{SettingQuery::Matching{.text = q.text, .page = q.page.next()}}
                }
            })
        );
    }
}

std::vector<SettingsPlan::ChangedEntry> SettingsPlan::changed_entries_(const PageView& at) const {
    TASTY_SEAT_BODY(SettingsPlan);
    using Kind = ChangedEntry::Kind;
    std::vector<ChangedEntry> out;
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    if (!port)
        return out;
    const std::span<const RecentEdits::Entry> recent = port->recent().newest_first();
    if (!recent.empty()) {
        out.push_back(ChangedEntry{.kind = Kind::Header, .text = kRecentHeader});
        RowIndex row{};
        for (const RecentEdits::Entry& edit : recent) {
            out.push_back(ChangedEntry{.kind = Kind::Recent, .id = edit.made.id, .at = row});
            row = row.next();
        }
    }
    std::vector<svc::SettingId> unsaved;
    for (const SettingWords& w : kSettingWords) {
        if (!has_own_row(w.id) || !svc::is_wired(w.id))
            continue;
        if (port->pending_value(w.id) || answered_badly(port->last_verdict(w.id)))
            unsaved.push_back(w.id);
    }
    std::ranges::sort(unsaved, std::ranges::less{}, [](svc::SettingId id) {
        return LabelOrder{id};
    });
    std::vector<svc::SettingId> differs = settings_differing(state_.access_, at);
    std::erase_if(differs, [&](svc::SettingId id) {
        return std::ranges::find(unsaved, id) != unsaved.end();
    });
    if (!differs.empty()) {
        out.push_back(ChangedEntry{.kind = Kind::Header, .text = kDiffersHeader});
        for (const svc::SettingId id : differs)
            out.push_back(ChangedEntry{.kind = Kind::Differs, .id = id});
    }
    if (!unsaved.empty()) {
        out.push_back(ChangedEntry{.kind = Kind::Header, .text = kUnsavedHeader});
        for (const svc::SettingId id : unsaved)
            out.push_back(ChangedEntry{.kind = Kind::Unsaved, .id = id});
    }
    return out;
}

void SettingsPlan::build_changed_(SettingQuery::ListPage page) {
    TASTY_SEAT_BODY(SettingsPlan);
    const std::span<const ChangedEntry> listed{state_.changed_seen_};
    if (listed.empty()) {
        list_.add(
            std::make_unique<HdValueRow>(
                HdValueRow::Spec{.label = kNothingChangedLabel, .value = {}}
            )
        );
        return;
    }
    for (const ChangedEntry& e : page.rows_of(listed)) {
        switch (e.kind) {
            case ChangedEntry::Kind::Header:
                list_.add(std::make_unique<HdHeaderRow>(e.text));
                break;
            case ChangedEntry::Kind::Recent:
                list_.add(std::make_unique<State::RecentRow>(e.at));
                break;
            case ChangedEntry::Kind::Differs:
            case ChangedEntry::Kind::Unsaved:
                list_.add(std::make_unique<State::ChangedRow>(e.id));
                break;
        }
    }
    if (page.continues(listed)) {
        list_.add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kNextLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{SettingQuery{SettingQuery::Changed{page.next()}}}
            })
        );
    }
}

Transition SettingsPlan::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(SettingsPlan);
    const auto* changed = std::get_if<SettingQuery::Changed>(&state_.query_.arm);
    if (changed == nullptr)
        return Transition{};
    std::vector<ChangedEntry> now = changed_entries_(at.view());
    if (now == state_.changed_seen_)
        return Transition{};
    state_.changed_seen_ = std::move(now);
    list_.clear();
    build_changed_(changed->page);
    return Transition{};
}

Row SettingsState::SearchRow::describe(const SettingsState&, const RowView&) const {
    TASTY_SEAT_BODY(SearchRow);
    Row r{};
    r.kind = RowKind::Action;
    r.icon = app::hd::IconId::Search;
    (void)r.label.assign(kSearchLabel);
    (void)r.label.append(text_.view());
    return r;
}

Transition SettingsState::SearchRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(SearchRow);
    if (!cx.at.ctx.find) {
        s.refusals_.add();
        return Transition{};
    }
    return cx.at.ctx.find->open(cx.at.ctx, text_.view());
}

Row SettingsState::RecentRow::describe(const SettingsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(RecentRow);
    Row r{};
    r.kind = RowKind::Action;
    const infra::OptRef<SettingsPort> port = cx.at.ctx.settings;
    if (!port)
        return r;
    const infra::OptRef<const RecentEdits::Entry> edit = port->recent().find(at_);
    if (!edit)
        return r;
    const svc::SettingId id = edit->made.id;
    (void)r.label.assign(kUndoWord);
    (void)r.label.append(": ");
    (void)r.label.append(words_of(id).label);
    r.value = setting_value_label(id, s.access_.current(id, cx.at));
    return r;
}

Transition SettingsState::RecentRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(RecentRow);
    const infra::OptRef<SettingsPort> port = cx.at.ctx.settings;
    const auto now = s.access_.now(cx.at.view());
    if (!port || !now || !port->undo_recent(at_, *now))
        s.refusals_.add();
    return Transition{};
}

std::optional<RowKey> SettingsState::ChangedRow::key() const {
    TASTY_SEAT_BODY(ChangedRow);
    return jump_.key();
}

Row SettingsState::ChangedRow::describe(const SettingsState&, const RowView& cx) const {
    TASTY_SEAT_BODY(ChangedRow);
    return jump_.describe(cx);
}

Transition SettingsState::ChangedRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ChangedRow);
    if (!cx.at.ctx.launches.confirm) {
        s.refusals_.add();
        return Transition{};
    }
    ConfirmPage::Spec ask{};
    ask.title = words_of(id_).label;
    ask.body = kChangedBody;
    ask.choices = kChangedChoices;
    s.changed_ = ChangedAsk{.ticket = cx.at.ctx.launches.confirm->mint(), .id = id_};
    ask.ask = s.changed_.ticket;
    ask.initial = kGoChoice;
    return cx.at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

Transition SettingsState::changed_confirmed_(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    const svc::SettingId id = changed_.id;
    const Transition done = choice == kResetChoice ? access_.reset(id, at)
                                                   : SettingJumpRow{id}.select(RowCx{.at = at});
    if (const auto push = done.as_push())
        return Transition::replace(push->page, push->arg);
    return Transition::pop();
}

std::optional<Transition> SettingsPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(SettingsPlan);
    if (const auto c = answer.answering<ConfirmAnswer>(state_.storage_ticket_))
        return c->choice ? state_.storage_confirmed_(*c->choice, at) : Transition::pop();
    if (const auto c = answer.answering<ConfirmAnswer>(state_.changed_.ticket))
        return c->choice ? state_.changed_confirmed_(*c->choice, at) : Transition::pop();
    if (const std::optional<Transition> said = state_.scope_answer_(answer, at))
        return said;
    if (const std::optional<Transition> said = state_.access_.answer(answer, at))
        return said;
    return state_.scripts_entry_.answer(answer, at);
}

PageId SettingsPlan::id() const {
    TASTY_SEAT_BODY(SettingsPlan);
    return PageId::HdSettingsGroup;
}

std::string_view SettingsPlan::title() const {
    TASTY_SEAT_BODY(SettingsPlan);
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&state_.query_.arm))
        return group_info(g->group).title;
    if (std::get_if<SettingQuery::Alphabetical>(&state_.query_.arm))
        return group_info(SettingGroup::SystemAlphabetical).title;
    if (std::get_if<SettingQuery::CoreOverrides>(&state_.query_.arm))
        return group_info(SettingGroup::CoreOverrides).title;
    if (std::get_if<SettingQuery::OverridePick>(&state_.query_.arm))
        return kPickTitle;
    if (std::get_if<SettingQuery::Matching>(&state_.query_.arm))
        return group_info(SettingGroup::Find).title;
    if (std::get_if<SettingQuery::Changed>(&state_.query_.arm))
        return group_info(SettingGroup::Changed).title;
    return group_info(SettingGroup::SystemUnwired).title;
}

void SettingsPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(SettingsPlan);
    state_.scripts_entry_.on_facts(at.ctx.session);
    state_.core_running_ = at.ctx.session.core_loaded;
    state_.offers_scripts_ = at.ctx.session.offers_scripts();
    state_.in_game_ = at.ctx.session.core_loaded && !at.ctx.session.front_end;
    state_.can_reload_ = state_.reload_known_(at.view());
    state_.read_overrides_(at);
}

Footnote SettingsPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(SettingsPlan);
    Footnote note = state_.access_.footnote(row_key(i), at);
    if (!list_.help(i).empty())
        (void)note.help.assign(list_.help(i));
    return note;
}

std::optional<RowKey> SettingsPlan::preferred_focus(const PageView&) const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    if (std::holds_alternative<SettingQuery::Matching>(state_.query_.arm))
        return state_.first_hit_;
    const auto* g = std::get_if<SettingQuery::ByGroup>(&state_.query_.arm);
    if (g == nullptr || !g->focus)
        return std::nullopt;
    return setting_row_key(*g->focus);
}

infra::Tally SettingsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    return state_.refusals_.sum(state_.access_.refusals()).sum(state_.scripts_entry_.refusals());
}

app::StatusDemand SettingsPlan::status_demand() const {
    TASTY_SEAT_BODY(SettingsPlan);
    return state_.shows_drives_ ? app::StatusDemand::vitals() : app::StatusDemand{};
}

ISettingHost::Shown SettingsState::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(SettingsState);
    Shown out = access_.shown(id, at);
    if (asks_scope_(id, at))
        out.steps = false;
    return out;
}

void SettingsState::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    if (core_scope_()) {
        (void)step_core_(id, dir, at);
    } else if (asks_scope_(id, at.view())) {
        refusals_.add();
    } else {
        access_.step(id, dir, at);
    }
}

Transition SettingsState::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    if (core_scope_()) {
        if (!edits_in_place(placement_of(id).widget) || !shown(id, at.view()).enabled) {
            refusals_.add();
            return Transition{};
        }
        if (svc::runs_trial(id))
            return try_core_(id, at);
        (void)step_core_(id, CycleDir::Next, at);
        return Transition{};
    }
    if (asks_scope_(id, at.view()))
        return ask_scope_(id, at);
    return access_.open(id, at);
}

void SettingsState::refuse() {
    TASTY_SEAT_BODY(SettingsState);
    refusals_.add();
}

void SettingsState::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    if (core_scope_()) {
        (void)write_core_(id, edit, at);
    } else {
        (void)access_.write(id, edit, at);
    }
}

bool SettingsState::core_scope_() const noexcept {
    TASTY_SEAT_BODY(SettingsState);
    return std::holds_alternative<SettingQuery::CoreOverrides>(query_.arm);
}

void SettingsState::resolve_core_(PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    if (!at.ctx.session.core_loaded || at.ctx.session.front_end)
        return;
    const std::optional<app::SessionIdentity> held = at.ctx.identity.copy();
    if (!held || held->core.empty())
        return;
    svc::IniCoreName name;
    (void)name.assign(held->core.view());
    core_ = name;
}

bool SettingsState::asks_scope_(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(SettingsState);
    if (core_scope_() || !access_.present(at) || !at.ctx.launches.confirm)
        return false;
    if (!edits_in_place(placement_of(id).widget))
        return false;
    if (at.ctx.settings->view().of(id).source.kind != svc::SettingSource::Kind::ExactCore)
        return false;
    return scope_name_(id, at).has_value();
}

std::optional<svc::IniCoreName> SettingsState::scope_name_(
    svc::SettingId id,
    const PageView& at
) const {
    TASTY_SEAT_BODY(SettingsState);
    if (at.ctx.settings) {
        const app::SettingsView& view = at.ctx.settings->view();
        const svc::SettingSource source = view.of(id).source;
        const std::string_view header = bare_section(view.section_name(source));
        if (source.kind == svc::SettingSource::Kind::ExactCore && !header.empty()) {
            svc::IniCoreName name;
            (void)name.assign(header);
            return name;
        }
    }
    return core_;
}

bool SettingsState::write_core_(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    const std::optional<svc::IniCoreName> name = scope_name_(id, at.view());
    const auto now = access_.now(at.view());
    const bool scoped = svc::traits_of(id).scopes != svc::ScopeRule::GlobalOnly;
    if (!port || !name || !now || !scoped || !svc::is_wired(id)) {
        refusals_.add();
        return false;
    }
    const svc::IniEdit ask{.id = id, .scope = svc::IniScope::core(*name), .edit = edit};
    if (!port->set(ask, *now)) {
        refusals_.add();
        return false;
    }
    return true;
}

bool SettingsState::step_core_(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    const std::optional<svc::SettingValue> next = setting_stepped(
        id,
        access_.current(id, at.view()),
        dir
    );
    if (!next || !shown(id, at.view()).enabled) {
        refusals_.add();
        return false;
    }
    if (svc::runs_trial(id)) {
        access_.hold_untried(id, *next, at);
        return true;
    }
    return write_core_(id, svc::SettingEdit::assign(*next), at);
}

Transition SettingsState::try_core_(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    const std::optional<svc::IniCoreName> name = scope_name_(id, at.view());
    if (!name || svc::traits_of(id).scopes == svc::ScopeRule::GlobalOnly) {
        refusals_.add();
        return Transition{};
    }
    return access_.try_value(id, svc::IniScope::core(*name), at);
}

void SettingsState::read_overrides_(PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    if (listed_.empty() || !at.ctx.settings)
        return;
    const app::SettingsView& view = at.ctx.settings->view();
    for (const svc::SettingId id : listed_)
        core_sets_[infra::ordinal(id)] = view.of(id).source.kind
            == svc::SettingSource::Kind::ExactCore;
}

void SettingsPlan::build_overrides_(PageCall& at) {
    TASTY_SEAT_BODY(SettingsPlan);
    if (!state_.core_) {
        list_.add(std::make_unique<HdHeaderRow>(kNoCoreLabel));
        return;
    }
    const std::vector<svc::SettingId> keys = keys_by_label([](svc::SettingId k) {
        return offers_override(k);
    });
    for (const svc::SettingId id : keys)
        add_override_(id, false);
    list_.add(
        std::make_unique<HdPushRow>(HdPushRow::Spec{
            .label = kAddOverrideLabel,
            .page = PageId::HdSettingsGroup,
            .arg = PageArg{SettingQuery{SettingQuery::OverridePick{}}}
        })
    );
    add_override_(svc::SettingId::Main, true);
    add_override_(svc::SettingId::Waitmount, true);
    state_.read_overrides_(at);
}

void SettingsPlan::add_override_(svc::SettingId id, bool always_shown) {
    TASTY_SEAT_BODY(SettingsPlan);
    state_.listed_.push_back(id);
    const State::Gate sets{State::Gate::Kind::CoreSets, id};
    if (always_shown) {
        list_.add(std::make_unique<SettingRow>(id));
    } else {
        add_gated_(std::make_unique<SettingRow>(id), sets);
    }
    list_.add(std::make_unique<State::OverrideRemoveRow>(id)).gate = sets;
}

void SettingsPlan::build_pick_(SettingQuery::ListPage page) {
    TASTY_SEAT_BODY(SettingsPlan);
    if (!state_.core_) {
        list_.add(std::make_unique<HdHeaderRow>(kNoCoreLabel));
        return;
    }
    const std::vector<svc::SettingId> keys = keys_by_label([](svc::SettingId k) {
        return offers_override(k) && svc::is_wired(k);
    });
    const std::span<const svc::SettingId> listed{keys};
    for (const svc::SettingId id : page.rows_of(listed))
        list_.add(std::make_unique<State::OverridePickRow>(id));
    if (page.continues(listed))
        list_.add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kNextLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{SettingQuery{SettingQuery::OverridePick{page.next()}}}
            })
        );
}

std::optional<RowKey> SettingsState::OverrideRemoveRow::key() const {
    TASTY_SEAT_BODY(OverrideRemoveRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(id_));
}

Row SettingsState::OverrideRemoveRow::describe(const SettingsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(OverrideRemoveRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(kRemoveOverrideLabel);
    (void)r.value.assign(words_of(id_).label);
    r.enabled = s.access_.present(cx.at);
    return r;
}

Transition SettingsState::OverrideRemoveRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(OverrideRemoveRow);
    (void)s.write_core_(id_, svc::SettingEdit::remove(), cx.at);
    return Transition{};
}

std::optional<RowKey> SettingsState::OverridePickRow::key() const {
    TASTY_SEAT_BODY(OverridePickRow);
    return setting_row_key(id_);
}

Row SettingsState::OverridePickRow::describe(const SettingsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(OverridePickRow);
    const ISettingHost::Shown shown = s.access_.shown(id_, cx.at);
    Row r{};
    r.kind = RowKind::Submenu;
    r.icon = placement_of(id_).icon;
    r.value = shown.value;
    r.marks = shown.marks;
    (void)r.label.assign(words_of(id_).label);
    return r;
}

Transition SettingsState::OverridePickRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(OverridePickRow);
    if (!s.write_core_(id_, svc::SettingEdit::assign(s.access_.current(id_, cx.at.view())), cx.at))
        return Transition{};
    return Transition::pop();
}

Transition SettingsState::ask_scope_(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    scope_asked_ = id;
    ConfirmPage::Spec ask{};
    ask.title = words_of(id).label;
    ask.body = kScopeBody;
    ask.choices = kScopeChoices;
    scope_ticket_ = at.ctx.launches.confirm->mint();
    ask.ask = scope_ticket_;
    ask.initial = kThisCore;
    return at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

std::optional<Transition> SettingsState::scope_answer_(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    const auto confirmed = answer.answering<ConfirmAnswer>(scope_ticket_);
    if (!confirmed)
        return std::nullopt;
    return confirmed->choice ? scope_confirmed_(*confirmed->choice, at) : Transition::pop();
}

Transition SettingsState::scope_confirmed_(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    const svc::SettingId id = scope_asked_;
    scope_asked_ = svc::SettingId::kCount;
    if (id == svc::SettingId::kCount)
        return Transition::pop();
    if (choice == kThisCore) {
        if (svc::runs_trial(id)) {
            const Transition tried = try_core_(id, at);
            const auto push = tried.as_push();
            return push ? Transition::replace(push->page, push->arg) : Transition::pop();
        }
        (void)step_core_(id, CycleDir::Next, at);
        return Transition::pop();
    }
    const Transition edit = access_.open(id, at);
    if (const auto push = edit.as_push())
        return Transition::replace(push->page, push->arg);
    return Transition::pop();
}

Row SettingsState::ScriptsVerbRow::describe(const SettingsState&, const RowView&) const {
    TASTY_SEAT_BODY(ScriptsVerbRow);
    Row r{};
    r.kind = RowKind::Submenu;
    (void)r.label.assign(label_);
    return r;
}

Transition SettingsState::ScriptsVerbRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ScriptsVerbRow);
    return s.scripts_entry_.open(cx.at);
}

SettingsState::ViewValue SettingsState::headline_(StatusPane pane, const PageView& at) const {
    TASTY_SEAT_BODY(SettingsState);
    ViewValue out{};
    switch (pane) {
        case StatusPane::Drives: {
            const SystemFacts& f = at.ctx.sys;
            std::string s = f.storage_usb ? "USB"
                                          : (f.storage_sd_fallback ? "SD (no USB)" : "SD card");
            if (const std::optional<proto::FileSize> free = games_free_space(at.ctx)) {
                s += ", ";
                s += format_free_space(*free, FreeSpaceStyle::Hd);
                s += " free";
            }
            (void)out.assign(s);
            break;
        }
        case StatusPane::Sound: {
            if (!access_.present(at))
                break;
            const svc::SettingId rate_key = svc::SettingId::HdmiAudio96k;
            std::string s{setting_value_label(rate_key, access_.current(rate_key, at)).view()};
            s += ", ";
            const bool filtered = at.ctx.audio
                && at.ctx.audio->pump.filter_enable() == svc::AfilterEnable::On;
            if (!filtered) {
                s += "no filter";
            } else {
                const std::string_view name = at.ctx.audio->pump.filter_name();
                s += name.empty() ? std::string_view{"filter on"} : name;
            }
            (void)out.assign(s);
            break;
        }
        case StatusPane::NetworkStatus:
        case StatusPane::System:
        case StatusPane::VideoOutput:
        case StatusPane::IniProblems:
        case StatusPane::LinkHealth:
        case StatusPane::MenuRenderer:
        case StatusPane::kCount:
            break;
    }
    return out;
}

SettingsState::ViewValue SettingsState::boot_switches_(const PageView& at) const {
    TASTY_SEAT_BODY(SettingsState);
    ViewValue out{};
    if (!at.ctx.status_port || !at.ctx.status_port->services()) {
        (void)out.assign("Not available");
        return out;
    }
    const app::ServicesView& view = *at.ctx.status_port->services();
    const app::SwitchState cpu = view.of(app::ServiceSwitch::CpuIsolation);
    const app::SwitchState usb = view.of(app::ServiceSwitch::UsbFullSpeed);
    if (!cpu.value && !usb.value) {
        (void)out.assign("Not in this image");
        return out;
    }
    const bool cpu_on = cpu.value == app::SwitchValue::On;
    const bool usb_on = usb.value == app::SwitchValue::On;
    if (cpu_on && usb_on) {
        (void)out.assign("CPU isolation, USB FS");
    } else if (cpu_on) {
        (void)out.assign("CPU isolation");
    } else if (usb_on) {
        (void)out.assign("USB full speed");
    } else {
        (void)out.assign("Both off");
    }
    return out;
}

std::optional<RowKey> SettingsState::ViewRow::key() const {
    TASTY_SEAT_BODY(ViewRow);
    return push_row_key(PageId::HdStatusPane, pane_);
}

Row SettingsState::ViewRow::describe(const SettingsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(ViewRow);
    Row r{};
    r.kind = RowKind::Submenu;
    (void)r.label.assign(label_);
    r.value = s.headline_(pane_, cx.at);
    return r;
}

Transition SettingsState::ViewRow::select(SettingsState&, const RowCx&) {
    TASTY_SEAT_BODY(ViewRow);
    return Transition::push(PageId::HdStatusPane, PageArg{pane_});
}

Row SettingsState::NoteRow::describe(const SettingsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(NoteRow);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(label_);
    switch (verb_) {
        case SettingVerb::BootSwitches:
            r.value = s.boot_switches_(cx.at);
            break;
        case SettingVerb::RestartMenu:
            r.kind = RowKind::Action;
            r.enabled = false;
            r.marks = r.marks.with(app::hd::RowMarks::Mark::NotImplemented);
            break;
        case SettingVerb::LockNow:
            r.kind = RowKind::Action;
            r.enabled = s.can_lock_now_(cx.at);
            break;
        case SettingVerb::LinuxConsole:
            r.kind = RowKind::Action;
            r.enabled = s.can_open_console_(cx.at);
            break;
        case SettingVerb::Scripts:
        case SettingVerb::Reboot:
        case SettingVerb::StorageDevice:
        case SettingVerb::CheckStorage:
        case SettingVerb::ReloadCore:
        case SettingVerb::ReturnToMenu:
        case SettingVerb::HelpDocs:
        case SettingVerb::SystemReport:
        case SettingVerb::kCount:
            break;
    }
    return r;
}

Transition SettingsState::NoteRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(NoteRow);
    if (verb_ == SettingVerb::RestartMenu)
        s.refusals_.add();

    if (verb_ == SettingVerb::LockNow && s.can_lock_now_(cx.at.view())) {
        cx.at.menu.lock.lock_now();
        return Transition::close_all();
    }
    if (verb_ == SettingVerb::LinuxConsole && s.can_open_console_(cx.at.view())) {
        const ScriptRequest shell = ScriptRequest::linux_console();

        if (const std::optional<Transition>
                said = StillRunningNotice{.path = shell.argv0(), .place = NoticePlace::Over}.open(
                    cx.at
                ))
            return *said;
        return cx.at.ctx.launches.script->open(PageId::FbTerminal, shell);
    }
    return Transition{};
}

bool SettingsState::can_lock_now_(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(SettingsState);
    const MenuLockKnobs& k = at.ctx.menu.lock;
    return k.locked() && k.unlocked_for == std::chrono::seconds::zero();
}

bool SettingsState::can_open_console_(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(SettingsState);
    return at.ctx.session.console_view
        && at.ctx.launches.script.has_value()
        && at.ctx.sys.tools.has(app::ImageTool::Agetty);
}

std::optional<app::StorageDevice> SettingsState::storage_next_(const PageView& at) const {
    TASTY_SEAT_BODY(SettingsState);
    if (!at.ctx.status_port || !at.ctx.status_port->services())
        return std::nullopt;
    return at.ctx.status_port->services()->next_storage;
}

std::optional<app::StorageDevice> SettingsState::storage_other_(const PageView& at) const {
    TASTY_SEAT_BODY(SettingsState);
    const std::optional<app::StorageDevice> next = storage_next_(at);
    if (!next)
        return std::nullopt;
    if (*next == app::StorageDevice::Usb)
        return app::StorageDevice::SdCard;
    if (!at.ctx.sys.usb_mounted)
        return std::nullopt;
    return app::StorageDevice::Usb;
}

bool SettingsState::StorageCheckRow::shown(const SettingsState&, const RowView& cx) const {
    TASTY_SEAT_BODY(StorageCheckRow);
    return cx.at.ctx.session.front_end_live();
}

Row SettingsState::StorageCheckRow::describe(const SettingsState&, const RowView& cx) const {
    TASTY_SEAT_BODY(StorageCheckRow);
    Row r{};
    r.kind = RowKind::Submenu;
    (void)r.label.assign(label_);
    r.enabled = app::checker_of(cx.at.ctx.sys.tools) != app::CardChecker::None;
    if (!r.enabled)
        (void)r.value.assign(kNoCheckTool);
    return r;
}

Transition SettingsState::StorageCheckRow::select(SettingsState&, const RowCx& cx) {
    TASTY_SEAT_BODY(StorageCheckRow);
    if (app::checker_of(cx.at.ctx.sys.tools) == app::CardChecker::None)
        return Transition{};
    return Transition::push(PageId::StorageCheck);
}

bool SettingsState::StorageDeviceRow::shown(const SettingsState&, const RowView& cx) const {
    TASTY_SEAT_BODY(StorageDeviceRow);
    return cx.at.ctx.launches.confirm.has_value();
}

Row SettingsState::StorageDeviceRow::describe(const SettingsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(StorageDeviceRow);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(label_);
    const std::optional<app::StorageDevice> next = s.storage_next_(cx.at);
    r.enabled = s.storage_other_(cx.at).has_value();
    if (next)
        (void)r.value.assign(*next == app::StorageDevice::Usb ? kUsbWord : kSdWord);
    return r;
}

Transition SettingsState::StorageDeviceRow::select(SettingsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(StorageDeviceRow);
    const std::optional<app::StorageDevice> other = s.storage_other_(cx.at.view());
    if (!other || !cx.at.ctx.launches.confirm) {
        s.refusals_.add();
        return Transition{};
    }
    ConfirmPage::Spec ask{};
    ask.title = label_;
    ask.body = *other == app::StorageDevice::Usb ? std::span<const std::string_view>{kUseUsbBody}
                                                 : std::span<const std::string_view>{kUseSdBody};
    ask.choices = kYesNo;
    s.storage_ticket_ = cx.at.ctx.launches.confirm->mint();
    ask.ask = s.storage_ticket_;
    ask.initial = kOnNo;
    return cx.at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

Transition SettingsState::storage_confirmed_(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(SettingsState);
    if (choice != kYes)
        return Transition::pop();
    const std::optional<app::StorageDevice> other = storage_other_(at.view());
    if (!other) {
        refusals_.add();
        return Transition::pop();
    }
    if (at.ctx.settings && !at.ctx.settings->edits_sent_first()) {
        refusals_.add();
        return Transition{};
    }
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::SetStorageDevice{.device = *other}))
        refusals_.add();
    return Transition::close_all();
}

Transition SettingsState::LoadAction::on_yes(SettingsState& s, PageCall& at) {
    TASTY_SEAT_BODY(LoadAction);
    if (at.ctx.settings && !at.ctx.settings->edits_sent_first()) {
        s.refusals_.add();
        return Transition{};
    }
    const bool reload = which_ == Which::ReloadCore;
    const std::string_view path = reload ? at.menu.now_playing.core_image() : app::kFrontEndImage;
    const bool manifest = reload && app::xml_kind_of(path) == app::XmlKind::Mra;
    const app::CmdVerb::LoadCore load{
        path,
        manifest ? app::CmdVerb::RbfOrMra::Mra : app::CmdVerb::RbfOrMra::Rbf
    };
    if (path.empty() || !at.ctx.route || !at.ctx.route->on(load))
        s.refusals_.add();
    return Transition::close_all();
}

Transition SettingsState::RebootAction::on_yes(SettingsState& s, PageCall& at) {
    TASTY_SEAT_BODY(RebootAction);
    if (at.ctx.settings && !at.ctx.settings->edits_sent_first()) {
        s.refusals_.add();
        return Transition{};
    }
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::Reboot{}))
        s.refusals_.add();
    return Transition::close_all();
}

}
