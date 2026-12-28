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

std::vector<svc::SettingId> settings_differing(const SettingAccess& access) {
    std::vector<svc::SettingId> keys;
    if (!access.present())
        return keys;
    for (const SettingWords& w : kSettingWords) {
        if (!has_own_row(w.id) || !svc::is_wired(w.id))
            continue;
        if (access.current(w.id) != access.built_in(w.id))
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

bool SettingGroupRow::shown() const {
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

Row SettingGroupRow::describe(const RowCx&) const {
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

SettingsPlan::SettingsPlan(const HdPlanInputs& in, const SettingQuery& query)
    : query_(query),
      ctx_(in.ctx),
      now_playing_(in.now_playing),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm),
      scripts_entry_(in.ctx.session),
      core_running_(in.ctx.session.core_loaded) {
    TASTY_SEAT_BODY(SettingsPlan);
    can_reload_ = reload_known_();
    in_game_ = ctx_.session.core_loaded && !ctx_.session.front_end;
    scripts_entry_.bind(ctx_);
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&query_.arm)) {
        if (g->group == SettingGroup::SystemAlphabetical) {
            query_ = SettingQuery{SettingQuery::Alphabetical{}};
        } else if (g->group == SettingGroup::SystemUnwired) {
            query_ = SettingQuery{SettingQuery::Unwired{}};
        } else if (g->group == SettingGroup::CoreOverrides) {
            query_ = SettingQuery{SettingQuery::CoreOverrides{}};
        } else if (g->group == SettingGroup::Find) {
            query_ = SettingQuery{SettingQuery::Matching{}};
        } else if (g->group == SettingGroup::Changed) {
            query_ = SettingQuery{SettingQuery::Changed{}};
        }
    }
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&query_.arm)) {
        build_group_(*g);
    } else if (const auto* a = std::get_if<SettingQuery::Alphabetical>(&query_.arm)) {
        build_jumps_(false, a->page);
    } else if (const auto* u = std::get_if<SettingQuery::Unwired>(&query_.arm)) {
        build_jumps_(true, u->page);
    } else if (std::holds_alternative<SettingQuery::CoreOverrides>(query_.arm)) {
        resolve_core_();
        build_overrides_();
    } else if (const auto* p = std::get_if<SettingQuery::OverridePick>(&query_.arm)) {
        resolve_core_();
        build_pick_(p->page);
    } else if (const auto* m = std::get_if<SettingQuery::Matching>(&query_.arm)) {
        build_matching_(*m);
    } else if (const auto* c = std::get_if<SettingQuery::Changed>(&query_.arm)) {
        changed_seen_ = changed_entries_();
        build_changed_(c->page);
    }
}

IRow& SettingsPlan::add_(std::unique_ptr<IRow> row) {
    refs_.emplace_back(*row);
    owned_.push_back(std::move(row));
    return refs_.back();
}

IRow& SettingsPlan::add_gated_(std::unique_ptr<IRow> row, const bool& when) {
    IRow& inner = *row;
    owned_.push_back(std::move(row));
    return add_(std::make_unique<HdGatedRow>(inner, when));
}

IRow& SettingsPlan::add_laid_(const SettingLayoutRow& laid, std::unique_ptr<IRow> row) {
    if (laid.gate == RowGate::InGame)
        return add_gated_(std::move(row), in_game_);
    return add_(std::move(row));
}

void SettingsPlan::add_help_(const IRow& row, std::string_view help) {
    helps_.push_back(Help{.row = row, .text = help});
}

bool SettingsPlan::reload_known_() const noexcept {
    return core_running_ && !now_playing_.core_image().empty();
}

void SettingsPlan::build_group_(const SettingQuery::ByGroup& q) {
    TASTY_SEAT_BODY(SettingsPlan);
    bool hidden = false;
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != q.group)
            continue;
        if (r.kind == SettingLayoutRow::Kind::Verb) {
            add_verb_(r);
            continue;
        }
        if (r.kind == SettingLayoutRow::Kind::View) {
            shows_drives_ = shows_drives_ || r.pane == StatusPane::Drives;
            add_(std::make_unique<ViewRow>(*this, r));
            continue;
        }
        if (r.kind == SettingLayoutRow::Kind::Status) {
            if (std::unique_ptr<IRow> row = status_setting_row(r.status, ctx_))
                add_laid_(r, std::move(row));
            continue;
        }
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
        add_(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kMoreLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{
                    SettingQuery{SettingQuery::ByGroup{.group = q.group, .tier = SettingTier::More}}
                }
            })
        );
    }

    if (asks_ && !ctx_.launches.confirm)
        refusals_.add();
}

void SettingsPlan::add_verb_(const SettingLayoutRow& r) {
    TASTY_SEAT_BODY(SettingsPlan);
    switch (r.verb) {
        case SettingVerb::Scripts:
            add_(std::make_unique<ScriptsVerbRow>(*this, r.label));
            break;
        case SettingVerb::Reboot:
            asks_ = true;
            add_help_(
                add_(
                    std::make_unique<HdAskRow>(HdAskRow::Spec{
                        .label = r.label,
                        .body = kRebootBody,
                        .action = reboot_action_,
                        .confirm = ctx_.launches.confirm
                    })
                ),
                kRebootHelp
            );
            break;
        case SettingVerb::StorageDevice:
            asks_ = true;
            add_help_(add_(std::make_unique<StorageDeviceRow>(*this, r.label)), kStorageHelp);
            break;
        case SettingVerb::ReloadCore:
            asks_ = true;
            add_help_(
                add_gated_(
                    std::make_unique<HdAskRow>(HdAskRow::Spec{
                        .label = r.label,
                        .body = kReloadBody,
                        .action = reload_action_,
                        .confirm = ctx_.launches.confirm
                    }),
                    can_reload_
                ),
                kReloadHelp
            );
            break;
        case SettingVerb::RestartMenu:
            add_help_(add_(std::make_unique<NoteRow>(*this, r)), kRestartMenuHelp);
            break;
        case SettingVerb::ReturnToMenu:
            asks_ = true;
            add_help_(
                add_gated_(
                    std::make_unique<HdAskRow>(HdAskRow::Spec{
                        .label = r.label,
                        .body = kMainMenuBody,
                        .action = main_menu_action_,
                        .confirm = ctx_.launches.confirm
                    }),
                    core_running_
                ),
                kMainMenuHelp
            );
            break;
        case SettingVerb::BootSwitches:
            add_help_(add_(std::make_unique<NoteRow>(*this, r)), kBootSwitchesHelp);
            break;
        case SettingVerb::LockNow:
            add_help_(add_(std::make_unique<NoteRow>(*this, r)), kLockNowHelp);
            break;
        case SettingVerb::HelpDocs: {

            auto docs = std::make_unique<HelpDocsRow>(r.label, ctx_);
            const std::string_view why = docs->why_greyed();
            const IRow& row = add_(std::move(docs));
            if (!why.empty())
                add_help_(row, why);
            break;
        }
        case SettingVerb::SystemReport:
            add_(std::make_unique<SystemReportRow>(r.label, ctx_));
            break;
        case SettingVerb::LinuxConsole:
            add_help_(add_(std::make_unique<NoteRow>(*this, r)), kLinuxConsoleHelp);
            break;
        case SettingVerb::kCount:
            break;
    }
}

void SettingsPlan::build_jumps_(bool unwired_only, SettingQuery::ListPage page) {
    TASTY_SEAT_BODY(SettingsPlan);
    std::array<svc::SettingId, svc::kSettingCount> keys{};
    std::size_t count = 0;
    for (const SettingWords& w : kSettingWords) {
        if (setting_home_of(w.id) == svc::SettingId::kCount)
            continue;
        if (unwired_only
            && svc::is_wired(w.id)
            && !access_.shown(w.id).marks.has(app::hd::RowMarks::Mark::NotImplemented))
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
        add_(std::make_unique<SettingJumpRow>(id));
    if (page.continues(listed)) {
        const SettingQuery::ListPage next = page.next();
        const SettingQuery more = unwired_only ? SettingQuery{SettingQuery::Unwired{next}}
                                               : SettingQuery{SettingQuery::Alphabetical{next}};
        add_(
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
    add_(std::make_unique<SearchRow>(*this, q.text));
    const std::vector<SettingSearch::Hit> hits = SettingSearch::matching(q.text.view());
    if (hits.empty()) {
        const bool short_text = SettingSearch::too_short(q.text.view());
        add_(
            std::make_unique<HdValueRow>(
                HdValueRow::Spec{.label = short_text ? kTooShortLabel : kNoHitsLabel, .value = {}}
            )
        );
        return;
    }
    const std::span<const SettingSearch::Hit> listed{hits};
    for (const SettingSearch::Hit& hit : q.page.rows_of(listed)) {
        IRow& row = hit.status != StatusSetting::kCount
            ? add_(std::make_unique<SettingJumpRow>(hit.status))
            : add_(std::make_unique<SettingJumpRow>(hit.id, SettingJumpRow::Shows::Path));
        if (!first_hit_)
            first_hit_ = row.key();
    }
    if (q.page.continues(listed)) {
        add_(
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

std::vector<SettingsPlan::ChangedEntry> SettingsPlan::changed_entries_() const {
    TASTY_SEAT_BODY(SettingsPlan);
    using Kind = ChangedEntry::Kind;
    std::vector<ChangedEntry> out;
    const infra::OptRef<SettingsPort> port = access_.port();
    if (!port)
        return out;
    const std::span<const RecentEdits::Entry> recent = port->recent().newest_first();
    if (!recent.empty()) {
        out.push_back(ChangedEntry{.kind = Kind::Header, .text = kRecentHeader});
        RowIndex at{};
        for (const RecentEdits::Entry& edit : recent) {
            out.push_back(ChangedEntry{.kind = Kind::Recent, .id = edit.made.id, .at = at});
            at = at.next();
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
    std::vector<svc::SettingId> differs = settings_differing(access_);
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
    const std::span<const ChangedEntry> listed{changed_seen_};
    if (listed.empty()) {
        add_(
            std::make_unique<HdValueRow>(
                HdValueRow::Spec{.label = kNothingChangedLabel, .value = {}}
            )
        );
        return;
    }
    for (const ChangedEntry& e : page.rows_of(listed)) {
        switch (e.kind) {
            case ChangedEntry::Kind::Header:
                add_(std::make_unique<HdHeaderRow>(e.text));
                break;
            case ChangedEntry::Kind::Recent:
                add_(std::make_unique<RecentRow>(*this, e.at));
                break;
            case ChangedEntry::Kind::Differs:
            case ChangedEntry::Kind::Unsaved:
                add_(std::make_unique<ChangedRow>(*this, e.id));
                break;
        }
    }
    if (page.continues(listed)) {
        add_(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kNextLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{SettingQuery{SettingQuery::Changed{page.next()}}}
            })
        );
    }
}

Transition SettingsPlan::on_tick() {
    TASTY_SEAT_BODY(SettingsPlan);
    const auto* changed = std::get_if<SettingQuery::Changed>(&query_.arm);
    if (changed == nullptr)
        return Transition{};
    std::vector<ChangedEntry> now = changed_entries_();
    if (now == changed_seen_)
        return Transition{};
    changed_seen_ = std::move(now);
    refs_.clear();
    owned_.clear();
    build_changed_(changed->page);
    return Transition{};
}

Row SettingsPlan::SearchRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SearchRow);
    Row r{};
    r.kind = RowKind::Action;
    r.icon = app::hd::IconId::Search;
    (void)r.label.assign(kSearchLabel);
    (void)r.label.append(text_.view());
    return r;
}

Transition SettingsPlan::SearchRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SearchRow);
    if (!plan_.ctx_.find) {
        plan_.refusals_.add();
        return Transition{};
    }
    return plan_.ctx_.find->open(plan_.ctx_, text_.view());
}

Row SettingsPlan::RecentRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(RecentRow);
    Row r{};
    r.kind = RowKind::Action;
    const infra::OptRef<SettingsPort> port = plan_.access_.port();
    if (!port)
        return r;
    const infra::OptRef<const RecentEdits::Entry> edit = port->recent().find(at_);
    if (!edit)
        return r;
    const svc::SettingId id = edit->made.id;
    (void)r.label.assign(kUndoWord);
    (void)r.label.append(": ");
    (void)r.label.append(words_of(id).label);
    r.value = setting_value_label(id, plan_.access_.current(id));
    return r;
}

Transition SettingsPlan::RecentRow::select(const RowCx&) {
    TASTY_SEAT_BODY(RecentRow);
    const infra::OptRef<SettingsPort> port = plan_.access_.port();
    const auto now = plan_.access_.now();
    if (!port || !now || !port->undo_recent(at_, *now))
        plan_.refusals_.add();
    return Transition{};
}

std::optional<RowKey> SettingsPlan::ChangedRow::key() const {
    TASTY_SEAT_BODY(ChangedRow);
    return jump_.key();
}

Row SettingsPlan::ChangedRow::describe(const RowCx& cx) const {
    TASTY_SEAT_BODY(ChangedRow);
    return jump_.describe(cx);
}

Transition SettingsPlan::ChangedRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ChangedRow);
    if (!plan_.ctx_.launches.confirm) {
        plan_.refusals_.add();
        return Transition{};
    }
    ConfirmPage::Spec ask{};
    ask.title = words_of(id_).label;
    ask.body = kChangedBody;
    ask.choices = kChangedChoices;
    ask.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
    ask.initial = kGoChoice;
    return plan_.ctx_.launches.confirm->open(PageId::Confirm, ask);
}

Transition SettingsPlan::ChangedRow::on_confirm(RowIndex choice) {
    TASTY_SEAT_BODY(ChangedRow);
    const Transition done = choice == kResetChoice ? plan_.access_.reset(id_)
                                                   : jump_.select(RowCx{});
    if (const auto push = done.as_push())
        return Transition::replace(push->page, push->arg);
    return Transition::pop();
}

PageId SettingsPlan::id() const {
    TASTY_SEAT_BODY(SettingsPlan);
    return PageId::HdSettingsGroup;
}

std::string_view SettingsPlan::title() const {
    TASTY_SEAT_BODY(SettingsPlan);
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&query_.arm))
        return group_info(g->group).title;
    if (std::get_if<SettingQuery::Alphabetical>(&query_.arm))
        return group_info(SettingGroup::SystemAlphabetical).title;
    if (std::get_if<SettingQuery::CoreOverrides>(&query_.arm))
        return group_info(SettingGroup::CoreOverrides).title;
    if (std::get_if<SettingQuery::OverridePick>(&query_.arm))
        return kPickTitle;
    if (std::get_if<SettingQuery::Matching>(&query_.arm))
        return group_info(SettingGroup::Find).title;
    if (std::get_if<SettingQuery::Changed>(&query_.arm))
        return group_info(SettingGroup::Changed).title;
    return group_info(SettingGroup::SystemUnwired).title;
}

std::span<const std::reference_wrapper<IRow>> SettingsPlan::rows() const {
    TASTY_SEAT_BODY(SettingsPlan);
    return refs_;
}

RowCx SettingsPlan::row_cx() const {
    TASTY_SEAT_BODY(SettingsPlan);
    return RowCx{.settings = infra::OptRef<ISettingHost>{host_}};
}

void SettingsPlan::refresh(const SystemFacts&, const SessionFacts& session) {
    TASTY_SEAT_BODY(SettingsPlan);
    scripts_entry_.on_facts(session);
    core_running_ = session.core_loaded;
    in_game_ = session.core_loaded && !session.front_end;
    can_reload_ = reload_known_();
    read_overrides_();
}

Footnote SettingsPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(SettingsPlan);
    Footnote note = access_.footnote(focused);
    for (const Help& h : helps_) {
        if (&h.row.get() != &focused)
            continue;
        (void)note.help.assign(h.text);
        break;
    }
    return note;
}

std::optional<RowKey> SettingsPlan::preferred_focus() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    if (std::holds_alternative<SettingQuery::Matching>(query_.arm))
        return first_hit_;
    const auto* g = std::get_if<SettingQuery::ByGroup>(&query_.arm);
    if (g == nullptr || !g->focus)
        return std::nullopt;
    return setting_row_key(*g->focus);
}

infra::Tally SettingsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    return refusals_.sum(access_.refusals()).sum(scripts_entry_.refusals());
}

app::StatusDemand SettingsPlan::status_demand() const {
    TASTY_SEAT_BODY(SettingsPlan);
    return shows_drives_ ? app::StatusDemand::vitals() : app::StatusDemand{};
}

ISettingHost::Shown SettingsPlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(SettingsPlan);
    Shown out = access_.shown(id);
    if (asks_scope_(id))
        out.steps = false;
    return out;
}

void SettingsPlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(SettingsPlan);
    if (core_scope_()) {
        (void)step_core_(id, dir);
    } else if (asks_scope_(id)) {
        refusals_.add();
    } else {
        access_.step(id, dir);
    }
}

Transition SettingsPlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(SettingsPlan);
    if (core_scope_()) {
        if (!edits_in_place(placement_of(id).widget) || !shown(id).enabled) {
            refusals_.add();
            return Transition{};
        }
        if (svc::runs_trial(id))
            return try_core_(id);
        (void)step_core_(id, CycleDir::Next);
        return Transition{};
    }
    if (asks_scope_(id))
        return scope_ask_.open(id);
    return access_.open(id);
}

void SettingsPlan::refuse() {
    TASTY_SEAT_BODY(SettingsPlan);
    refusals_.add();
}

void SettingsPlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(SettingsPlan);
    if (core_scope_()) {
        (void)write_core_(id, edit);
    } else {
        (void)access_.write(id, edit);
    }
}

bool SettingsPlan::core_scope_() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    return std::holds_alternative<SettingQuery::CoreOverrides>(query_.arm);
}

void SettingsPlan::resolve_core_() {
    TASTY_SEAT_BODY(SettingsPlan);
    if (!ctx_.session.core_loaded || ctx_.session.front_end)
        return;
    const std::optional<app::SessionIdentity> held = ctx_.identity.copy();
    if (!held || held->core.empty())
        return;
    svc::IniCoreName name;
    (void)name.assign(held->core.view());
    core_ = name;
}

bool SettingsPlan::asks_scope_(svc::SettingId id) const {
    TASTY_SEAT_BODY(SettingsPlan);
    if (core_scope_() || !access_.present() || !ctx_.launches.confirm)
        return false;
    if (!edits_in_place(placement_of(id).widget))
        return false;
    if (access_.port()->view().of(id).source.kind != svc::SettingSource::Kind::ExactCore)
        return false;
    return scope_name_(id).has_value();
}

std::optional<svc::IniCoreName> SettingsPlan::scope_name_(svc::SettingId id) const {
    TASTY_SEAT_BODY(SettingsPlan);
    if (access_.port()) {
        const app::SettingsView& view = access_.port()->view();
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

bool SettingsPlan::write_core_(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(SettingsPlan);
    const infra::OptRef<SettingsPort> port = access_.port();
    const std::optional<svc::IniCoreName> name = scope_name_(id);
    const auto now = access_.now();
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

bool SettingsPlan::step_core_(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(SettingsPlan);
    const std::optional<svc::SettingValue> next = setting_stepped(id, access_.current(id), dir);
    if (!next || !shown(id).enabled) {
        refusals_.add();
        return false;
    }
    if (svc::runs_trial(id)) {
        access_.hold_untried(id, *next);
        return true;
    }
    return write_core_(id, svc::SettingEdit::assign(*next));
}

Transition SettingsPlan::try_core_(svc::SettingId id) {
    TASTY_SEAT_BODY(SettingsPlan);
    const std::optional<svc::IniCoreName> name = scope_name_(id);
    if (!name || svc::traits_of(id).scopes == svc::ScopeRule::GlobalOnly) {
        refusals_.add();
        return Transition{};
    }
    return access_.try_value(id, svc::IniScope::core(*name));
}

void SettingsPlan::read_overrides_() {
    TASTY_SEAT_BODY(SettingsPlan);
    if (listed_.empty() || !access_.port())
        return;
    const app::SettingsView& view = access_.port()->view();
    for (const svc::SettingId id : listed_)
        core_sets_[infra::ordinal(id)] = view.of(id).source.kind
            == svc::SettingSource::Kind::ExactCore;
}

void SettingsPlan::build_overrides_() {
    TASTY_SEAT_BODY(SettingsPlan);
    if (!core_) {
        add_(std::make_unique<HdHeaderRow>(kNoCoreLabel));
        return;
    }
    const std::vector<svc::SettingId> keys = keys_by_label([](svc::SettingId k) {
        return offers_override(k);
    });
    for (const svc::SettingId id : keys)
        add_override_(id, false);
    add_(
        std::make_unique<HdPushRow>(HdPushRow::Spec{
            .label = kAddOverrideLabel,
            .page = PageId::HdSettingsGroup,
            .arg = PageArg{SettingQuery{SettingQuery::OverridePick{}}}
        })
    );
    add_override_(svc::SettingId::Main, true);
    add_override_(svc::SettingId::Waitmount, true);
    read_overrides_();
}

void SettingsPlan::add_override_(svc::SettingId id, bool always_shown) {
    TASTY_SEAT_BODY(SettingsPlan);
    listed_.push_back(id);
    const bool& sets = core_sets_[infra::ordinal(id)];
    if (always_shown) {
        add_(std::make_unique<SettingRow>(id));
    } else {
        add_gated_(std::make_unique<SettingRow>(id), sets);
    }
    add_gated_(std::make_unique<OverrideRemoveRow>(*this, id), sets);
}

void SettingsPlan::build_pick_(SettingQuery::ListPage page) {
    TASTY_SEAT_BODY(SettingsPlan);
    if (!core_) {
        add_(std::make_unique<HdHeaderRow>(kNoCoreLabel));
        return;
    }
    const std::vector<svc::SettingId> keys = keys_by_label([](svc::SettingId k) {
        return offers_override(k) && svc::is_wired(k);
    });
    const std::span<const svc::SettingId> listed{keys};
    for (const svc::SettingId id : page.rows_of(listed))
        add_(std::make_unique<OverridePickRow>(*this, id));
    if (page.continues(listed))
        add_(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = kNextLabel,
                .page = PageId::HdSettingsGroup,
                .arg = PageArg{SettingQuery{SettingQuery::OverridePick{page.next()}}}
            })
        );
}

std::optional<RowKey> SettingsPlan::OverrideRemoveRow::key() const {
    TASTY_SEAT_BODY(OverrideRemoveRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(id_));
}

Row SettingsPlan::OverrideRemoveRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(OverrideRemoveRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(kRemoveOverrideLabel);
    (void)r.value.assign(words_of(id_).label);
    r.enabled = plan_.access_.present();
    return r;
}

Transition SettingsPlan::OverrideRemoveRow::select(const RowCx&) {
    TASTY_SEAT_BODY(OverrideRemoveRow);
    (void)plan_.write_core_(id_, svc::SettingEdit::remove());
    return Transition{};
}

std::optional<RowKey> SettingsPlan::OverridePickRow::key() const {
    TASTY_SEAT_BODY(OverridePickRow);
    return setting_row_key(id_);
}

Row SettingsPlan::OverridePickRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(OverridePickRow);
    const ISettingHost::Shown shown = plan_.access_.shown(id_);
    Row r{};
    r.kind = RowKind::Submenu;
    r.icon = placement_of(id_).icon;
    r.value = shown.value;
    r.marks = shown.marks;
    (void)r.label.assign(words_of(id_).label);
    return r;
}

Transition SettingsPlan::OverridePickRow::select(const RowCx&) {
    TASTY_SEAT_BODY(OverridePickRow);
    if (!plan_.write_core_(id_, svc::SettingEdit::assign(plan_.access_.current(id_))))
        return Transition{};
    return Transition::pop();
}

Transition SettingsPlan::ScopeAsk::open(svc::SettingId id) {
    TASTY_SEAT_BODY(ScopeAsk);
    asked_ = id;
    ConfirmPage::Spec ask{};
    ask.title = words_of(id).label;
    ask.body = kScopeBody;
    ask.choices = kScopeChoices;
    ask.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
    ask.initial = kThisCore;
    return plan_.ctx_.launches.confirm->open(PageId::Confirm, ask);
}

Transition SettingsPlan::ScopeAsk::on_confirm(RowIndex choice) {
    TASTY_SEAT_BODY(ScopeAsk);
    const svc::SettingId id = asked_;
    asked_ = svc::SettingId::kCount;
    if (id == svc::SettingId::kCount)
        return Transition::pop();
    if (choice == kThisCore) {
        if (svc::runs_trial(id)) {
            const Transition tried = plan_.try_core_(id);
            const auto push = tried.as_push();
            return push ? Transition::replace(push->page, push->arg) : Transition::pop();
        }
        (void)plan_.step_core_(id, CycleDir::Next);
        return Transition::pop();
    }
    const Transition edit = plan_.access_.open(id);
    if (const auto push = edit.as_push())
        return Transition::replace(push->page, push->arg);
    return Transition::pop();
}

Row SettingsPlan::ScriptsVerbRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ScriptsVerbRow);
    Row r{};
    r.kind = RowKind::Submenu;
    (void)r.label.assign(label_);
    return r;
}

Transition SettingsPlan::ScriptsVerbRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ScriptsVerbRow);
    return plan_.scripts_entry_.open(plan_.ctx_);
}

SettingsPlan::ViewValue SettingsPlan::headline_(StatusPane pane) const {
    TASTY_SEAT_BODY(SettingsPlan);
    ViewValue out{};
    switch (pane) {
        case StatusPane::Drives: {
            const SystemFacts& f = ctx_.sys;
            std::string s = f.storage_usb ? "USB"
                                          : (f.storage_sd_fallback ? "SD (no USB)" : "SD card");
            if (const std::optional<proto::FileSize> free = games_free_space(ctx_)) {
                s += ", ";
                s += format_free_space(*free, FreeSpaceStyle::Hd);
                s += " free";
            }
            (void)out.assign(s);
            break;
        }
        case StatusPane::Sound: {
            if (!access_.present())
                break;
            const svc::SettingId rate_key = svc::SettingId::HdmiAudio96k;
            std::string s{setting_value_label(rate_key, access_.current(rate_key)).view()};
            s += ", ";
            const bool filtered = ctx_.audio
                && ctx_.audio->filter_enable() == svc::AfilterEnable::On;
            if (!filtered) {
                s += "no filter";
            } else {
                const std::string_view name = ctx_.audio->filter_name();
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

SettingsPlan::ViewValue SettingsPlan::boot_switches_() const {
    TASTY_SEAT_BODY(SettingsPlan);
    ViewValue out{};
    if (!ctx_.status_port || !ctx_.status_port->services()) {
        (void)out.assign("Not available");
        return out;
    }
    const app::ServicesView& view = *ctx_.status_port->services();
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

std::optional<RowKey> SettingsPlan::ViewRow::key() const {
    TASTY_SEAT_BODY(ViewRow);
    return push_row_key(PageId::HdStatusPane, pane_);
}

Row SettingsPlan::ViewRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ViewRow);
    Row r{};
    r.kind = RowKind::Submenu;
    (void)r.label.assign(label_);
    r.value = plan_.headline_(pane_);
    return r;
}

Transition SettingsPlan::ViewRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ViewRow);
    return Transition::push(PageId::HdStatusPane, PageArg{pane_});
}

Row SettingsPlan::NoteRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(NoteRow);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(label_);
    switch (verb_) {
        case SettingVerb::BootSwitches:
            r.value = plan_.boot_switches_();
            break;
        case SettingVerb::RestartMenu:
            r.kind = RowKind::Action;
            r.enabled = false;
            r.marks = r.marks.with(app::hd::RowMarks::Mark::NotImplemented);
            break;
        case SettingVerb::LockNow:
            r.kind = RowKind::Action;
            r.enabled = plan_.can_lock_now_();
            break;
        case SettingVerb::LinuxConsole:
            r.kind = RowKind::Action;
            r.enabled = plan_.can_open_console_();
            break;
        case SettingVerb::Scripts:
        case SettingVerb::Reboot:
        case SettingVerb::StorageDevice:
        case SettingVerb::ReloadCore:
        case SettingVerb::ReturnToMenu:
        case SettingVerb::HelpDocs:
        case SettingVerb::SystemReport:
        case SettingVerb::kCount:
            break;
    }
    return r;
}

Transition SettingsPlan::NoteRow::select(const RowCx&) {
    TASTY_SEAT_BODY(NoteRow);
    if (verb_ == SettingVerb::RestartMenu)
        plan_.refusals_.add();

    if (verb_ == SettingVerb::LockNow && plan_.can_lock_now_()) {
        plan_.ctx_.menu_lock.lock_now();
        return Transition::close_all();
    }
    if (verb_ == SettingVerb::LinuxConsole && plan_.can_open_console_()) {
        return plan_.ctx_.launches.script->open(PageId::FbTerminal, ScriptRequest::linux_console());
    }
    return Transition{};
}

bool SettingsPlan::can_lock_now_() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    const MenuLockKnobs& k = ctx_.menu.lock;
    return k.locked() && k.unlocked_for == std::chrono::seconds::zero();
}

bool SettingsPlan::can_open_console_() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    return ctx_.session.console_view && ctx_.launches.script.has_value();
}

std::optional<app::StorageDevice> SettingsPlan::StorageDeviceRow::next_() const {
    TASTY_SEAT_BODY(StorageDeviceRow);
    if (!plan_.ctx_.status_port || !plan_.ctx_.status_port->services())
        return std::nullopt;
    return plan_.ctx_.status_port->services()->next_storage;
}

std::optional<app::StorageDevice> SettingsPlan::StorageDeviceRow::other_() const {
    TASTY_SEAT_BODY(StorageDeviceRow);
    const std::optional<app::StorageDevice> next = next_();
    if (!next)
        return std::nullopt;
    if (*next == app::StorageDevice::Usb)
        return app::StorageDevice::SdCard;
    if (!plan_.ctx_.sys.usb_mounted)
        return std::nullopt;
    return app::StorageDevice::Usb;
}

bool SettingsPlan::StorageDeviceRow::shown() const {
    TASTY_SEAT_BODY(StorageDeviceRow);
    return plan_.ctx_.launches.confirm.has_value();
}

Row SettingsPlan::StorageDeviceRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(StorageDeviceRow);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(label_);
    const std::optional<app::StorageDevice> next = next_();
    r.enabled = other_().has_value();
    if (next)
        (void)r.value.assign(*next == app::StorageDevice::Usb ? kUsbWord : kSdWord);
    return r;
}

Transition SettingsPlan::StorageDeviceRow::select(const RowCx&) {
    TASTY_SEAT_BODY(StorageDeviceRow);
    const std::optional<app::StorageDevice> other = other_();
    if (!other || !plan_.ctx_.launches.confirm) {
        plan_.refusals_.add();
        return Transition{};
    }
    ConfirmPage::Spec ask{};
    ask.title = label_;
    ask.body = *other == app::StorageDevice::Usb ? std::span<const std::string_view>{kUseUsbBody}
                                                 : std::span<const std::string_view>{kUseSdBody};
    ask.choices = kYesNo;
    ask.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
    ask.initial = kOnNo;
    return plan_.ctx_.launches.confirm->open(PageId::Confirm, ask);
}

Transition SettingsPlan::StorageDeviceRow::on_confirm(RowIndex choice) {
    TASTY_SEAT_BODY(StorageDeviceRow);
    if (choice != kYes)
        return Transition::pop();
    const std::optional<app::StorageDevice> other = other_();
    if (!other) {
        plan_.refusals_.add();
        return Transition::pop();
    }
    if (plan_.ctx_.settings && !plan_.ctx_.settings->edits_sent_first()) {
        plan_.refusals_.add();
        return Transition{};
    }
    if (!push_ask(plan_.ctx_.ui_requests, app::UiRequest::SetStorageDevice{.device = *other}))
        plan_.refusals_.add();
    return Transition::close_all();
}

Transition SettingsPlan::LoadAction::on_yes() {
    TASTY_SEAT_BODY(LoadAction);
    if (plan_.ctx_.settings && !plan_.ctx_.settings->edits_sent_first()) {
        plan_.refusals_.add();
        return Transition{};
    }
    const bool reload = which_ == Which::ReloadCore;
    const std::string_view path = reload ? plan_.now_playing_.core_image() : app::kFrontEndImage;
    const bool manifest = reload && app::xml_kind_of(path) == app::XmlKind::Mra;
    const app::CmdVerb::LoadCore load{
        path,
        manifest ? app::CmdVerb::RbfOrMra::Mra : app::CmdVerb::RbfOrMra::Rbf
    };
    if (path.empty() || !plan_.ctx_.route || !plan_.ctx_.route->on(load))
        plan_.refusals_.add();
    return Transition::close_all();
}

Transition SettingsPlan::RebootAction::on_yes() {
    TASTY_SEAT_BODY(RebootAction);
    if (plan_.ctx_.settings && !plan_.ctx_.settings->edits_sent_first()) {
        plan_.refusals_.add();
        return Transition{};
    }
    if (!push_ask(plan_.ctx_.ui_requests, app::UiRequest::Reboot{}))
        plan_.refusals_.add();
    return Transition::close_all();
}

}
