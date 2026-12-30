// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_advanced_plans.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "app/identity_latch.h"
#include "app/recents/ui_write_lane.h"
#include "app/session_identity.h"
#include "ui/controller_port.h"
#include "ui/device_faces.h"
#include "ui/hd_plan_inputs.h"
#include "ui/input_code_names.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/settings/settings_port.h"

namespace mister::ui {

namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using app::input::DeviceKind;
using app::input::RosterEntry;

constexpr std::string_view kJoin = " + ";
constexpr std::string_view kSends = " > ";
constexpr std::string_view kNoRule = "empty";

struct RowWords {
    std::string_view label;
    std::string_view value{};
};

Row fact(RowKind kind, RowWords words) {
    Row r{};
    r.kind = kind;
    (void)r.label.assign(words.label);
    (void)r.value.assign(words.value);
    return r;
}

std::string codes_text(std::span<const svc::EvdevCode> codes) {
    std::string out;
    for (const svc::EvdevCode c : codes) {
        if (!out.empty())
            out += kJoin;
        out += input_code_label(c).view();
    }
    return out;
}

std::string buttons_text(svc::JoyMask pressed, std::span<const JoyMapPrompt> buttons) {
    std::string out;
    const RowSpan<const JoyMapPrompt> by_row{buttons};
    for (const RowIndex at : rows(by_row.size())) {
        const JoyMapPrompt& b = by_row[at];
        if (b.kind != PromptKind::Button)
            continue;
        const std::optional<svc::JoyMask> bit = AdvancedDoc::button_mask(at);
        if (!bit || !pressed.any(*bit))
            continue;
        if (!out.empty())
            out += kJoin;
        out += b.text();
    }
    return out;
}

std::string slot_text(svc::AdvancedSlot slot) {
    return std::string{slot.number().view()};
}

}

infra::OptRef<const svc::ConfigSnapshot> autofire_rates_of(const PageContext& ctx) {
    if (!ctx.settings)
        return {};
    return infra::OptRef<const svc::ConfigSnapshot>{ctx.settings->config()};
}

app::MapSources map_sources(const PageContext& ctx) {
    return app::MapSources{.files = infra::OptRef<const svc::Vfs>{ctx.files}, .writes = ctx.writes};
}

EngineCore engine_core_of(const PageContext& ctx) {
    EngineCore out{};
    if (const std::optional<app::SessionIdentity> cid = ctx.identity.copy()) {
        out.core = std::string(cid->core.view());
        out.j_names = std::string(cid->j_names.view());
    }
    return out;
}

Footnote HdEnginePlan::row_footnote(RowIndex row, const PageView&) const {
    TASTY_SEAT_BODY(HdEnginePlan);
    Footnote note{};
    if (count_.contains(row))
        (void)note.help.assign(row_help(row));
    return note;
}

infra::OptRef<const RosterEntry> HdEnginePlan::entry_of_(
    svc::KeyHash key,
    const PageView& at
) const {
    const app::input::DeviceRoster* roster = controller_roster(at.ctx);
    if (!roster)
        return {};
    return roster->find(key);
}

app::MapSources HdEnginePlan::sources_(const PageView& at) const {
    return app::MapSources{
        .files = infra::OptRef<const svc::Vfs>{at.ctx.files},
        .writes = at.ctx.writes
    };
}

infra::Tally HdEnginePlan::writes_seen_(const PageView& at) const {
    return at.ctx.writes ? infra::Tally{at.ctx.writes->writes()} : infra::Tally{};
}

namespace {

constexpr RowCount kRosterRows = RowCount::truncating(app::input::DeviceRoster::kMaxEntries);
constexpr RowIndex kNoMatchRow = row_after(kRosterRows);

}

HdEnginePickPlan::HdEnginePickPlan(const Spec& spec)
    : HdEnginePlan(std::string(spec.title)),
      spec_(spec) {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    make_rows_(kRosterRows + kOneRow);
}

infra::OptRef<const RosterEntry> HdEnginePickPlan::match_(RowIndex row, const PageView& at) const {
    const app::input::DeviceRoster* roster = controller_roster(at.ctx);
    if (!roster)
        return {};
    const RowSpan<const std::optional<RosterEntry>> entries{roster->entries};
    const infra::OptRef<const std::optional<RosterEntry>> held = entries.find(row);
    if (!held || !*held)
        return {};
    const RosterEntry& e = **held;
    switch (spec_.pick) {
        case EnginePick::Keyboards:
            if (e.kind != DeviceKind::Keyboard)
                return {};
            break;
        case EnginePick::LightGuns:
            if (e.kind != DeviceKind::LightGun)
                return {};
            break;
        case EnginePick::Any:
            break;
    }
    return infra::OptRef<const RosterEntry>{e};
}

bool HdEnginePickPlan::any_match_(const PageView& at) const {
    for (const RowIndex row : ui::rows(kRosterRows))
        if (match_(row, at))
            return true;
    return false;
}

bool HdEnginePickPlan::row_shown(RowIndex row, const PageView& at) const {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    if (row == kNoMatchRow)
        return !any_match_(at);
    return match_(row, at).has_value();
}

Row HdEnginePickPlan::row_describe(RowIndex row, const PageView& at) const {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    if (row == kNoMatchRow)
        return fact(RowKind::ReadOut, {.label = spec_.none});
    Row r{};
    r.kind = RowKind::Submenu;
    const infra::OptRef<const RosterEntry> e = match_(row, at);
    if (!e)
        return r;
    (void)r.label.assign(device_name_shown(at.ctx, *e));
    r.icon = device_kind_icon(e->kind);
    r.value_icon = device_bus_icon(e->bus);
    return r;
}

Transition HdEnginePickPlan::row_select(RowIndex row, PageCall& at) {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    const infra::OptRef<const RosterEntry> e = match_(row, at.view());
    if (!e)
        return Transition{};
    return Transition::push(spec_.target, PageArg{e->key});
}

std::string_view HdEnginePickPlan::row_help(RowIndex) const {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    return "Pick the device this page is for.";
}

HdAdvancedListPlan::HdAdvancedListPlan(const HdPlanInputs& in)
    : HdEnginePlan("Advanced rules"),
      device_(in.arg.device().value_or(svc::KeyHash{})),
      core_(engine_core_of(in.at.ctx)) {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    buttons_ = build_joymap_prompts(MapScope::Core, core_.j_names);
    make_rows_(kClearRow.next().before());
    seen_writes_ = writes_seen_(in.at.view());
    reload_(in.at);
}

void HdAdvancedListPlan::reload_(PageCall& at) {
    const infra::OptRef<const RosterEntry> e = entry_of_(device_, at.view());
    if (e)
        entry_ = *e;
    if (entry_)
        doc_.emplace(AdvancedDoc::load(*entry_, core_.core, sources_(at.view())));
}

void HdAdvancedListPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    const infra::Tally seen = writes_seen_(at.view());
    if (seen == seen_writes_ && doc_)
        return;
    seen_writes_ = seen;
    reload_(at);
}

std::string HdAdvancedListPlan::label_of(
    const AdvancedDoc& doc,
    svc::AdvancedSlot slot,
    std::span<const JoyMapPrompt> buttons
) {
    std::string out = "Rule " + slot_text(slot) + ": ";
    const std::string chord = codes_text(doc.inputs(slot));
    const std::string keys = codes_text(doc.outputs(slot));
    const std::string pressed = buttons_text(doc.buttons(slot), buttons);
    out += chord.empty() ? std::string{kNoRule} : chord;
    out += kSends;
    out += keys;
    if (!keys.empty() && !pressed.empty())
        out += kJoin;
    out += pressed;
    return out;
}

std::optional<svc::AdvancedSlot> HdAdvancedListPlan::rule_at_(RowIndex at) noexcept {
    if (!ui::rows(kFirstRule, kRules).contains(at))
        return std::nullopt;
    return app::advanced_slot_after(at - kFirstRule);
}

bool HdAdvancedListPlan::row_shown(RowIndex row, const PageView&) const {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    const std::optional<svc::AdvancedSlot> slot = rule_at_(row);
    if (!slot)
        return true;
    return doc_ && doc_->used(*slot);
}

Row HdAdvancedListPlan::row_describe(RowIndex row, const PageView&) const {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    if (!doc_)
        return fact(RowKind::ReadOut, {.label = row == kCountRow ? "Not available" : ""});
    if (row == kCountRow) {
        return fact(
            RowKind::ReadOut,
            {.label = "Rules in use",
             .value = std::to_string(doc_->count())
                 + " of "
                 + std::to_string(svc::AdvancedSlot::kCount)}
        );
    }
    if (row == kNewRow) {
        Row r = fact(
            RowKind::Action,
            {.label = "New rule", .value = doc_->first_free() ? "" : "Full"}
        );
        r.enabled = doc_->first_free().has_value();
        return r;
    }
    if (row == kClearRow) {
        Row r = fact(RowKind::Action, {.label = "Clear all rules"});
        r.enabled = doc_->count() > 0;
        return r;
    }
    Row r{};
    r.kind = RowKind::Submenu;
    if (const std::optional<svc::AdvancedSlot> slot = rule_at_(row))
        (void)r.label.assign(label_of(*doc_, *slot, buttons_));
    return r;
}

Transition HdAdvancedListPlan::row_select(RowIndex row, PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    if (!doc_ || !entry_) {
        refuse_();
        return Transition{};
    }
    if (row == kNewRow) {
        const std::optional<svc::AdvancedSlot> free = doc_->first_free();
        if (!free) {
            refuse_();
            return Transition{};
        }
        return Transition::push(PageId::AdvancedMapEdit, PageArg{device_, *free});
    }
    if (row == kClearRow) {
        if (doc_->count() == 0)
            return Transition{};
        if (!at.ctx.writes || !AdvancedDoc::forget(*entry_, core_.core, *at.ctx.writes)) {
            refuse_();
            return Transition{};
        }
        doc_.emplace(AdvancedDoc::load(*entry_, core_.core, app::MapSources{}));
        return Transition{};
    }
    const std::optional<svc::AdvancedSlot> slot = rule_at_(row);
    if (!slot)
        return Transition{};
    return Transition::push(PageId::AdvancedMapEdit, PageArg{device_, *slot});
}

std::string_view HdAdvancedListPlan::row_help(RowIndex at) const {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    if (at == kNewRow)
        return "Adds a rule; up to 32 per device.";
    if (at == kClearRow)
        return "Removes this device's advanced rules file.";
    if (at == kCountRow)
        return "A rule turns a chord on this device into keys and core buttons.";
    return "Select a rule to edit it.";
}

namespace {

using Field = HdAdvancedEditPlan::Field;

constexpr std::array kEditFields{
    Field::Chord,
    Field::Keys,
    Field::Buttons,
    Field::Record,
    Field::Pick,
    Field::Rate,
    Field::Delete
};
static_assert(
    [] {
        for (std::size_t i = 0; i < kEditFields.size(); ++i)
            if (infra::ordinal(kEditFields[i]) != i)
                return false;
        return kEditFields.size() == infra::ordinal(Field::kCount);
    }(),
    "every field once, in row order"
);

Field field_at(RowIndex at) noexcept {
    const infra::OptRef<const Field> f = RowSpan<const Field>{kEditFields}.find(at);
    return f ? *f : Field::kCount;
}

}

HdAdvancedEditPlan::HdAdvancedEditPlan(const HdPlanInputs& in)
    : HdEnginePlan("Rule"),
      core_(engine_core_of(in.at.ctx)),
      device_(in.arg.rule() ? in.arg.rule()->device : svc::KeyHash{}),
      slot_(in.arg.rule() ? in.arg.rule()->slot : svc::AdvancedSlot{}) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    buttons_ = build_joymap_prompts(MapScope::Core, core_.j_names);
    make_rows_(RowCount::truncating(infra::ordinal(Field::kCount)));
    seen_writes_ = writes_seen_(in.at.view());
    reload_(in.at);
}

void HdAdvancedEditPlan::reload_(PageCall& at) {
    const infra::OptRef<const RosterEntry> e = entry_of_(device_, at.view());
    if (e)
        entry_ = *e;
    if (entry_)
        doc_.emplace(
            AdvancedDoc::load(*entry_, core_.core, sources_(at.view()), autofire_rates_of(at.ctx))
        );
}

void HdAdvancedEditPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    const infra::Tally seen = writes_seen_(at.view());
    if (seen == seen_writes_ && doc_)
        return;
    seen_writes_ = seen;
    reload_(at);
}

bool HdAdvancedEditPlan::store_(PageCall& at) {
    if (!doc_ || !at.ctx.writes || !doc_->save(*at.ctx.writes)) {
        refuse_();
        return false;
    }
    return true;
}

Row HdAdvancedEditPlan::row_describe(RowIndex row, const PageView& at) const {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    const bool ready = doc_.has_value() && at.ctx.controllers;
    switch (field_at(row)) {
        case Field::Chord:
            return fact(
                RowKind::ReadOut,
                {.label = "Starts with", .value = doc_ ? codes_text(doc_->inputs(slot_)) : ""}
            );
        case Field::Keys:
            return fact(
                RowKind::ReadOut,
                {.label = "Sends keys", .value = doc_ ? codes_text(doc_->outputs(slot_)) : ""}
            );
        case Field::Buttons:
            return fact(
                RowKind::ReadOut,
                {.label = "Presses",
                 .value = doc_ ? buttons_text(doc_->buttons(slot_), buttons_) : ""}
            );
        case Field::Record: {
            Row r = fact(RowKind::Action, {.label = "Record chord and keys"});
            r.enabled = ready;
            return r;
        }
        case Field::Pick: {
            Row r = fact(RowKind::Submenu, {.label = "Choose buttons"});
            r.enabled = doc_.has_value();
            return r;
        }
        case Field::Rate: {
            Row r = fact(
                RowKind::Value,
                {.label = "Autofire rate", .value = doc_ ? doc_->rate_label(slot_) : ""}
            );
            r.steps = doc_.has_value();
            r.enabled = doc_.has_value();
            return r;
        }
        case Field::Delete: {
            Row r = fact(RowKind::Action, {.label = "Delete rule"});
            r.enabled = doc_ && doc_->used(slot_);
            return r;
        }
        case Field::kCount:
            break;
    }
    return Row{};
}

Transition HdAdvancedEditPlan::row_select(RowIndex row, PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    switch (field_at(row)) {
        case Field::Record:
            if (!doc_ || !at.ctx.controllers)
                break;
            return Transition::push(PageId::AdvancedMapCapture, PageArg{device_, slot_});
        case Field::Pick:
            if (!doc_)
                break;
            return Transition::push(PageId::AdvancedMapButtons, PageArg{device_, slot_});
        case Field::Rate:
            return row_step(row, CycleDir::Next, at);
        case Field::Delete:
            if (!doc_ || !doc_->used(slot_))
                break;
            doc_->erase(slot_);
            return store_(at) ? Transition::pop() : Transition{};
        case Field::Chord:
        case Field::Keys:
        case Field::Buttons:
            return Transition{};
        case Field::kCount:
            break;
    }
    refuse_();
    return Transition{};
}

Transition HdAdvancedEditPlan::row_step(RowIndex row, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    if (field_at(row) != Field::Rate || !doc_)
        return Transition{};
    if (dir == CycleDir::Next) {
        doc_->next_rate(slot_);
    } else {
        doc_->prev_rate(slot_);
    }
    (void)store_(at);
    return Transition{};
}

std::string_view HdAdvancedEditPlan::row_help(RowIndex at) const {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    switch (field_at(at)) {
        case Field::Chord:
        case Field::Keys:
        case Field::Buttons:
            return "What this rule reads and what it does.";
        case Field::Record:
            return "Press the chord, then the keys the rule sends.";
        case Field::Pick:
            return "The core buttons the rule presses.";
        case Field::Rate:
            return "Left/Right picks the rule's own autofire rate.";
        case Field::Delete:
            return "Deletes this rule; the rules after it move up.";
        case Field::kCount:
            break;
    }
    return {};
}

HdAdvancedButtonsPlan::HdAdvancedButtonsPlan(const HdPlanInputs& in)
    : HdEnginePlan("Rule buttons"),
      core_(engine_core_of(in.at.ctx)),
      device_(in.arg.rule() ? in.arg.rule()->device : svc::KeyHash{}),
      slot_(in.arg.rule() ? in.arg.rule()->slot : svc::AdvancedSlot{}) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    buttons_ = build_joymap_prompts(MapScope::Core, core_.j_names);
    make_rows_(RowCount::truncating(buttons_.size()));
    seen_writes_ = writes_seen_(in.at.view());
    reload_(in.at);
}

void HdAdvancedButtonsPlan::reload_(PageCall& at) {
    const infra::OptRef<const RosterEntry> e = entry_of_(device_, at.view());
    if (e)
        entry_ = *e;
    if (entry_)
        doc_.emplace(AdvancedDoc::load(*entry_, core_.core, sources_(at.view())));
}

void HdAdvancedButtonsPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const infra::Tally seen = writes_seen_(at.view());
    if (seen == seen_writes_ && doc_)
        return;
    seen_writes_ = seen;
    reload_(at);
}

infra::OptRef<const JoyMapPrompt> HdAdvancedButtonsPlan::prompt_(RowIndex at) const noexcept {
    return RowSpan<const JoyMapPrompt>{buttons_}.find(at);
}

bool HdAdvancedButtonsPlan::pressed_(RowIndex at) const {
    const std::optional<svc::JoyMask> bit = AdvancedDoc::button_mask(at);
    return doc_ && bit && doc_->buttons(slot_).any(*bit);
}

bool HdAdvancedButtonsPlan::row_shown(RowIndex row, const PageView&) const {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const infra::OptRef<const JoyMapPrompt> p = prompt_(row);
    return p && p->kind == PromptKind::Button;
}

Row HdAdvancedButtonsPlan::row_describe(RowIndex row, const PageView&) const {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const infra::OptRef<const JoyMapPrompt> p = prompt_(row);
    Row r = fact(
        RowKind::Toggle,
        {.label = p ? p->text() : "", .value = pressed_(row) ? "On" : "Off"}
    );
    if (pressed_(row))
        r.fill = infra::Percent::kFull;
    r.steps = true;
    r.enabled = doc_.has_value();
    return r;
}

Transition HdAdvancedButtonsPlan::row_select(RowIndex row, PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const std::optional<svc::JoyMask> bit = AdvancedDoc::button_mask(row);
    if (!doc_ || !bit || !at.ctx.writes) {
        refuse_();
        return Transition{};
    }
    const svc::JoyMask now = doc_->buttons(slot_);
    doc_->set_buttons(slot_, now.any(*bit) ? now.without(*bit) : now.with(*bit));
    if (!doc_->save(*at.ctx.writes))
        refuse_();
    return Transition{};
}

Transition HdAdvancedButtonsPlan::row_step(RowIndex row, CycleDir, PageCall& at) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    return row_select(row, at);
}

std::string_view HdAdvancedButtonsPlan::row_help(RowIndex) const {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    return "Select toggles whether the rule presses this button.";
}

}
