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

EngineCore engine_core_of(const PageContext& ctx) {
    EngineCore out{};
    if (const std::optional<app::SessionIdentity> cid = ctx.identity.copy()) {
        out.core = std::string(cid->core.view());
        out.j_names = std::string(cid->j_names.view());
    }
    return out;
}

bool HdEnginePlan::EngineRow::shown() const {
    TASTY_SEAT_BODY(EngineRow);
    return host_.row_shown(at_);
}

Row HdEnginePlan::EngineRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(EngineRow);
    return host_.row_describe(at_);
}

Transition HdEnginePlan::EngineRow::select(const RowCx&) {
    TASTY_SEAT_BODY(EngineRow);
    return host_.row_select(at_);
}

Transition HdEnginePlan::EngineRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(EngineRow);
    return host_.row_step(at_, dir);
}

void HdEnginePlan::make_rows_(RowCount count) {
    TASTY_SEAT_BODY(HdEnginePlan);
    for (const RowIndex at : ui::rows(count)) {
        owned_.push_back(std::make_unique<EngineRow>(*this, at));
        refs_.emplace_back(*owned_.back());
    }
}

Footnote HdEnginePlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdEnginePlan);
    Footnote note{};
    const RowSpan<const std::unique_ptr<IRow>> by_row{owned_};
    for (const RowIndex at : ui::rows(by_row.size())) {
        if (by_row[at].get() == &focused)
            (void)note.help.assign(row_help(at));
    }
    return note;
}

infra::OptRef<const RosterEntry> HdEnginePlan::entry_of_(svc::KeyHash key) const {
    const app::input::DeviceRoster* roster = controller_roster(ctx_);
    if (!roster)
        return {};
    return roster->find(key);
}

app::MapSources HdEnginePlan::sources_() const {
    return app::MapSources{
        .files = infra::OptRef<const svc::Vfs>{ctx_.files},
        .writes = ctx_.writes
    };
}

infra::Tally HdEnginePlan::writes_seen_() const {
    return ctx_.writes ? infra::Tally{ctx_.writes->writes()} : infra::Tally{};
}

namespace {

constexpr RowCount kRosterRows = RowCount::truncating(app::input::DeviceRoster::kMaxEntries);
constexpr RowIndex kNoMatchRow = row_after(kRosterRows);

}

HdEnginePickPlan::HdEnginePickPlan(const HdPlanInputs& in, const Spec& spec)
    : HdEnginePlan(in.ctx, std::string(spec.title)),
      spec_(spec) {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    make_rows_(kRosterRows + kOneRow);
}

infra::OptRef<const RosterEntry> HdEnginePickPlan::match_(RowIndex at) const {
    const app::input::DeviceRoster* roster = controller_roster(ctx_);
    if (!roster)
        return {};
    const RowSpan<const std::optional<RosterEntry>> entries{roster->entries};
    const infra::OptRef<const std::optional<RosterEntry>> held = entries.find(at);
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

bool HdEnginePickPlan::any_match_() const {
    for (const RowIndex at : ui::rows(kRosterRows))
        if (match_(at))
            return true;
    return false;
}

bool HdEnginePickPlan::row_shown(RowIndex at) const {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    if (at == kNoMatchRow)
        return !any_match_();
    return match_(at).has_value();
}

Row HdEnginePickPlan::row_describe(RowIndex at) const {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    if (at == kNoMatchRow)
        return fact(RowKind::ReadOut, {.label = spec_.none});
    Row r{};
    r.kind = RowKind::Submenu;
    const infra::OptRef<const RosterEntry> e = match_(at);
    if (!e)
        return r;
    (void)r.label.assign(device_name_shown(ctx_, *e));
    r.icon = device_kind_icon(e->kind);
    r.value_icon = device_bus_icon(e->bus);
    return r;
}

Transition HdEnginePickPlan::row_select(RowIndex at) {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    const infra::OptRef<const RosterEntry> e = match_(at);
    if (!e)
        return Transition{};
    return Transition::push(spec_.target, PageArg{e->key});
}

std::string_view HdEnginePickPlan::row_help(RowIndex) const {
    TASTY_SEAT_BODY(HdEnginePickPlan);
    return "Pick the device this page is for.";
}

HdAdvancedListPlan::HdAdvancedListPlan(const HdPlanInputs& in)
    : HdEnginePlan(in.ctx, "Advanced rules"),
      device_(in.arg.device().value_or(svc::KeyHash{})),
      core_(engine_core_of(in.ctx)) {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    buttons_ = build_joymap_prompts(MapScope::Core, core_.j_names);
    make_rows_(kClearRow.next().before());
    seen_writes_ = writes_seen_();
    reload_();
}

void HdAdvancedListPlan::reload_() {
    const infra::OptRef<const RosterEntry> e = entry_of_(device_);
    if (e)
        entry_ = *e;
    if (entry_)
        doc_.emplace(AdvancedDoc::load(*entry_, core_.core, sources_()));
}

void HdAdvancedListPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    const infra::Tally seen = writes_seen_();
    if (seen == seen_writes_ && doc_)
        return;
    seen_writes_ = seen;
    reload_();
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

bool HdAdvancedListPlan::row_shown(RowIndex at) const {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    const std::optional<svc::AdvancedSlot> slot = rule_at_(at);
    if (!slot)
        return true;
    return doc_ && doc_->used(*slot);
}

Row HdAdvancedListPlan::row_describe(RowIndex at) const {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    if (!doc_)
        return fact(RowKind::ReadOut, {.label = at == kCountRow ? "Not available" : ""});
    if (at == kCountRow) {
        return fact(
            RowKind::ReadOut,
            {.label = "Rules in use",
             .value = std::to_string(doc_->count())
                 + " of "
                 + std::to_string(svc::AdvancedSlot::kCount)}
        );
    }
    if (at == kNewRow) {
        Row r = fact(
            RowKind::Action,
            {.label = "New rule", .value = doc_->first_free() ? "" : "Full"}
        );
        r.enabled = doc_->first_free().has_value();
        return r;
    }
    if (at == kClearRow) {
        Row r = fact(RowKind::Action, {.label = "Clear all rules"});
        r.enabled = doc_->count() > 0;
        return r;
    }
    Row r{};
    r.kind = RowKind::Submenu;
    if (const std::optional<svc::AdvancedSlot> slot = rule_at_(at))
        (void)r.label.assign(label_of(*doc_, *slot, buttons_));
    return r;
}

Transition HdAdvancedListPlan::row_select(RowIndex at) {
    TASTY_SEAT_BODY(HdAdvancedListPlan);
    if (!doc_ || !entry_) {
        refuse_();
        return Transition{};
    }
    if (at == kNewRow) {
        const std::optional<svc::AdvancedSlot> free = doc_->first_free();
        if (!free) {
            refuse_();
            return Transition{};
        }
        return Transition::push(PageId::AdvancedMapEdit, PageArg{device_, *free});
    }
    if (at == kClearRow) {
        if (doc_->count() == 0)
            return Transition{};
        if (!ctx_.writes || !AdvancedDoc::forget(*entry_, core_.core, *ctx_.writes)) {
            refuse_();
            return Transition{};
        }
        doc_.emplace(AdvancedDoc::load(*entry_, core_.core, app::MapSources{}));
        return Transition{};
    }
    const std::optional<svc::AdvancedSlot> slot = rule_at_(at);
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
    : HdEnginePlan(in.ctx, "Rule"),
      core_(engine_core_of(in.ctx)),
      device_(in.arg.rule() ? in.arg.rule()->device : svc::KeyHash{}),
      slot_(in.arg.rule() ? in.arg.rule()->slot : svc::AdvancedSlot{}) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    buttons_ = build_joymap_prompts(MapScope::Core, core_.j_names);
    make_rows_(RowCount::truncating(infra::ordinal(Field::kCount)));
    seen_writes_ = writes_seen_();
    reload_();
}

void HdAdvancedEditPlan::reload_() {
    const infra::OptRef<const RosterEntry> e = entry_of_(device_);
    if (e)
        entry_ = *e;
    if (entry_)
        doc_.emplace(AdvancedDoc::load(*entry_, core_.core, sources_(), autofire_rates_of(ctx_)));
}

void HdAdvancedEditPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    const infra::Tally seen = writes_seen_();
    if (seen == seen_writes_ && doc_)
        return;
    seen_writes_ = seen;
    reload_();
}

bool HdAdvancedEditPlan::store_() {
    if (!doc_ || !ctx_.writes || !doc_->save(*ctx_.writes)) {
        refuse_();
        return false;
    }
    return true;
}

Row HdAdvancedEditPlan::row_describe(RowIndex at) const {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    const bool ready = doc_.has_value() && ctx_.controllers;
    switch (field_at(at)) {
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

Transition HdAdvancedEditPlan::row_select(RowIndex at) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    switch (field_at(at)) {
        case Field::Record:
            if (!doc_ || !ctx_.controllers)
                break;
            return Transition::push(PageId::AdvancedMapCapture, PageArg{device_, slot_});
        case Field::Pick:
            if (!doc_)
                break;
            return Transition::push(PageId::AdvancedMapButtons, PageArg{device_, slot_});
        case Field::Rate:
            return row_step(at, CycleDir::Next);
        case Field::Delete:
            if (!doc_ || !doc_->used(slot_))
                break;
            doc_->erase(slot_);
            return store_() ? Transition::pop() : Transition{};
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

Transition HdAdvancedEditPlan::row_step(RowIndex at, CycleDir dir) {
    TASTY_SEAT_BODY(HdAdvancedEditPlan);
    if (field_at(at) != Field::Rate || !doc_)
        return Transition{};
    if (dir == CycleDir::Next) {
        doc_->next_rate(slot_);
    } else {
        doc_->prev_rate(slot_);
    }
    (void)store_();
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
    : HdEnginePlan(in.ctx, "Rule buttons"),
      core_(engine_core_of(in.ctx)),
      device_(in.arg.rule() ? in.arg.rule()->device : svc::KeyHash{}),
      slot_(in.arg.rule() ? in.arg.rule()->slot : svc::AdvancedSlot{}) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    buttons_ = build_joymap_prompts(MapScope::Core, core_.j_names);
    make_rows_(RowCount::truncating(buttons_.size()));
    seen_writes_ = writes_seen_();
    reload_();
}

void HdAdvancedButtonsPlan::reload_() {
    const infra::OptRef<const RosterEntry> e = entry_of_(device_);
    if (e)
        entry_ = *e;
    if (entry_)
        doc_.emplace(AdvancedDoc::load(*entry_, core_.core, sources_()));
}

void HdAdvancedButtonsPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const infra::Tally seen = writes_seen_();
    if (seen == seen_writes_ && doc_)
        return;
    seen_writes_ = seen;
    reload_();
}

infra::OptRef<const JoyMapPrompt> HdAdvancedButtonsPlan::prompt_(RowIndex at) const noexcept {
    return RowSpan<const JoyMapPrompt>{buttons_}.find(at);
}

bool HdAdvancedButtonsPlan::pressed_(RowIndex at) const {
    const std::optional<svc::JoyMask> bit = AdvancedDoc::button_mask(at);
    return doc_ && bit && doc_->buttons(slot_).any(*bit);
}

bool HdAdvancedButtonsPlan::row_shown(RowIndex at) const {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const infra::OptRef<const JoyMapPrompt> p = prompt_(at);
    return p && p->kind == PromptKind::Button;
}

Row HdAdvancedButtonsPlan::row_describe(RowIndex at) const {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const infra::OptRef<const JoyMapPrompt> p = prompt_(at);
    Row r = fact(
        RowKind::Toggle,
        {.label = p ? p->text() : "", .value = pressed_(at) ? "On" : "Off"}
    );
    if (pressed_(at))
        r.fill = infra::Percent::kFull;
    r.steps = true;
    r.enabled = doc_.has_value();
    return r;
}

Transition HdAdvancedButtonsPlan::row_select(RowIndex at) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    const std::optional<svc::JoyMask> bit = AdvancedDoc::button_mask(at);
    if (!doc_ || !bit || !ctx_.writes) {
        refuse_();
        return Transition{};
    }
    const svc::JoyMask now = doc_->buttons(slot_);
    doc_->set_buttons(slot_, now.any(*bit) ? now.without(*bit) : now.with(*bit));
    if (!doc_->save(*ctx_.writes))
        refuse_();
    return Transition{};
}

Transition HdAdvancedButtonsPlan::row_step(RowIndex at, CycleDir) {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    return row_select(at);
}

std::string_view HdAdvancedButtonsPlan::row_help(RowIndex) const {
    TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
    return "Select toggles whether the rule presses this button.";
}

}
