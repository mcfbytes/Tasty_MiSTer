// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/settings_plan.h"

#include <algorithm>
#include <array>
#include <compare>
#include <functional>
#include <span>
#include <variant>

#include "app/ui_request.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "infra/saturating.h"
#include "ui/confirm_launch.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/pair_start.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_jump_row.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_row.h"
#include "ui/settings/setting_words.h"
#include "ui/settings/settings_port.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::array<std::string_view, 1> kRebootBody{"Reboot MiSTer?"};
constexpr std::string_view kMoreLabel = "More settings";
constexpr std::string_view kNextLabel = "Next page";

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
            return std::make_unique<HdPushRow>(spec);
        }
        case SettingLayoutRow::Kind::Header:
            return std::make_unique<HdHeaderRow>(r.label);
        case SettingLayoutRow::Kind::Separator:
            return std::make_unique<HdSeparatorRow>();
        case SettingLayoutRow::Kind::Verb:
        case SettingLayoutRow::Kind::Status:
            break;
    }
    return nullptr;
}

SettingQuery settings_query_of(SettingGroup group, SettingTier tier) noexcept {
    if (group == SettingGroup::SystemAlphabetical)
        return SettingQuery{SettingQuery::Alphabetical{}};
    if (group == SettingGroup::SystemUnwired)
        return SettingQuery{SettingQuery::Unwired{}};
    return SettingQuery{SettingQuery::ByGroup{.group = group, .tier = tier}};
}

bool SettingGroupRow::shown() const {
    TASTY_SEAT_BODY(SettingGroupRow);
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
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm),
      scripts_entry_(in.ctx.session) {
    TASTY_SEAT_BODY(SettingsPlan);
    scripts_entry_.bind(ctx_);
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&query_.arm)) {
        if (g->group == SettingGroup::SystemAlphabetical) {
            query_ = SettingQuery{SettingQuery::Alphabetical{}};
        } else if (g->group == SettingGroup::SystemUnwired) {
            query_ = SettingQuery{SettingQuery::Unwired{}};
        }
    }
    if (const auto* g = std::get_if<SettingQuery::ByGroup>(&query_.arm)) {
        build_group_(*g);
    } else if (const auto* a = std::get_if<SettingQuery::Alphabetical>(&query_.arm)) {
        build_jumps_(false, a->page);
    } else if (const auto* u = std::get_if<SettingQuery::Unwired>(&query_.arm)) {
        build_jumps_(true, u->page);
    }
}

void SettingsPlan::add_(std::unique_ptr<IRow> row) {
    refs_.emplace_back(*row);
    owned_.push_back(std::move(row));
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
        if (r.kind == SettingLayoutRow::Kind::Key
            && placement_of(r.key).tier != SettingTier::Everyday
            && placement_of(r.key).widget != SettingWidget::NoRow
            && q.tier == SettingTier::Everyday) {
            hidden = true;
            continue;
        }
        if (std::unique_ptr<IRow> row = settings_row_for(r))
            add_(std::move(row));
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
}

void SettingsPlan::add_verb_(const SettingLayoutRow& r) {
    TASTY_SEAT_BODY(SettingsPlan);
    switch (r.verb) {
        case SettingVerb::Scripts:
            add_(std::make_unique<ScriptsVerbRow>(*this, r.label));
            break;
        case SettingVerb::Reboot:
            add_(
                std::make_unique<HdAskRow>(HdAskRow::Spec{
                    .label = r.label,
                    .body = kRebootBody,
                    .action = reboot_action_,
                    .confirm = ctx_.launches.confirm
                })
            );
            if (!ctx_.launches.confirm)
                refusals_.add();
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
}

Footnote SettingsPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(SettingsPlan);
    return access_.footnote(focused);
}

std::optional<RowKey> SettingsPlan::preferred_focus() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    const auto* g = std::get_if<SettingQuery::ByGroup>(&query_.arm);
    if (g == nullptr || !g->focus)
        return std::nullopt;
    return setting_row_key(*g->focus);
}

infra::Tally SettingsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(SettingsPlan);
    return refusals_.sum(access_.refusals()).sum(scripts_entry_.refusals());
}

ISettingHost::Shown SettingsPlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(SettingsPlan);
    return access_.shown(id);
}

void SettingsPlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(SettingsPlan);
    access_.step(id, dir);
}

Transition SettingsPlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(SettingsPlan);
    return access_.open(id);
}

void SettingsPlan::refuse() {
    TASTY_SEAT_BODY(SettingsPlan);
    refusals_.add();
}

void SettingsPlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(SettingsPlan);
    (void)access_.write(id, edit);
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
