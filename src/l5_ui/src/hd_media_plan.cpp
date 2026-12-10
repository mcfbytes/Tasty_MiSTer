// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_media_plan.h"

#include <memory>
#include <string>

#include "app/hd/icon_id.h"
#include "app/session_identity.h"
#include "app/slot_occupancy.h"
#include "app/ui_request.h"
#include "infra/path_parts.h"
#include "infra/tally.h"
#include "ui/core_port.h"
#include "ui/hd_label.h"
#include "ui/hd_plan_inputs.h"
#include "ui/now_playing.h"
#include "ui/option_item.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

constexpr std::string_view kNothing = "(none)";
constexpr std::string_view kBootFile = " (boot file)";
constexpr std::string_view kSaveMemory = "Save game memory";
constexpr std::string_view kAsked = "Requested";

}

HdMediaPlan::HdMediaPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      now_playing_(in.now_playing),
      verbs_(in.verbs),
      front_end_(in.front_end),
      facts_(in.facts) {
    TASTY_SEAT_BODY(HdMediaPlan);
    walk_(in.items, in.env);
}

void HdMediaPlan::walk_(const proto::ItemTable& table, const BuildEnv& env) {
    refs_.clear();
    rows_.clear();
    conf_gen_ = env.conf_gen;
    save_.reset();
    if (page0_.run(table, env, !front_end_, verbs_, facts_)) {
        rows_.reserve(page0_.placer().slots().size());
        for (const OptionItem* slot : page0_.placer().slots()) {
            const std::optional<proto::FileRowId> row = slot->file_row();
            if (!row)
                continue;
            rows_.emplace_back(*this, *slot, *row);
        }

        const std::optional<proto::SaveTrigger> save = proto::find_save_trigger(table);
        if (save && save->usable(table, env.hdmask))
            save_ = save;
    }
    refs_.reserve(rows_.size() + 1);
    for (SlotRow& r : rows_)
        refs_.emplace_back(r);
    refs_.emplace_back(save_row_);
}

infra::OptRef<IHdRewalk> HdMediaPlan::rewalker() {
    TASTY_SEAT_BODY(HdMediaPlan);
    return infra::OptRef<IHdRewalk>{static_cast<IHdRewalk&>(*this)};
}

void HdMediaPlan::rewalk(const proto::ItemTable& table, const BuildEnv& env) {
    TASTY_SEAT_BODY(HdMediaPlan);
    walk_(table, env);
}

PageId HdMediaPlan::id() const {
    TASTY_SEAT_BODY(HdMediaPlan);
    return PageId::HdMedia;
}

std::string_view HdMediaPlan::title() const {
    TASTY_SEAT_BODY(HdMediaPlan);
    return "Media";
}

std::span<const std::reference_wrapper<IRow>> HdMediaPlan::rows() const {
    TASTY_SEAT_BODY(HdMediaPlan);
    return refs_;
}

infra::Tally HdMediaPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdMediaPlan);
    return refusals_;
}

infra::Tally HdMediaPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdMediaPlan);
    return published_;
}

app::hd::PageDescription::Row HdMediaPlan::slot_row_(
    const OptionItem& it,
    proto::FileRowId row
) const {
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    std::string label = hd_label(it.label);
    const std::optional<app::SlotHolding> held = ctx_.core ? ctx_.core->holding(row, conf_gen_)
                                                           : std::nullopt;
    if (held && held->source == app::SlotSource::Start)
        label.append(kBootFile);
    (void)r.label.assign(label);
    if (held && held->source != app::SlotSource::Empty && !held->name.empty()) {
        (void)r.value.assign(held->name.view());
        return r;
    }

    const std::string_view path = now_playing_.path_of(row);
    (void)r.value.assign(path.empty() ? kNothing : infra::basename(path));
    return r;
}

Transition HdMediaPlan::save_memory_() {
    if (!save_)
        return Transition{};
    const app::UiRequest::ResetCore ask{.edge = save_->edge(), .scope = app::CoreScope{conf_gen_}};
    if (!push_ask(ctx_.ui_requests, ask)) {
        refusals_.add();
        return Transition{};
    }
    published_.add();
    save_asked_ = true;
    return Transition{};
}

std::optional<RowKey> HdMediaPlan::SlotRow::key() const {
    TASTY_SEAT_BODY(SlotRow);

    return slot_row_key(row_);
}

app::hd::PageDescription::Row HdMediaPlan::SlotRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SlotRow);
    return plan_.slot_row_(item_, row_);
}

Transition HdMediaPlan::SlotRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SlotRow);
    return Transition::push(PageId::HdSlotSheet, PageArg{row_});
}

bool HdMediaPlan::SaveMemoryRow::shown() const {
    TASTY_SEAT_BODY(SaveMemoryRow);
    return plan_.save_.has_value() && plan_.ctx_.ui_requests.has_value();
}

app::hd::PageDescription::Row HdMediaPlan::SaveMemoryRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SaveMemoryRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    (void)r.label.assign(kSaveMemory);
    if (plan_.save_asked_) {
        (void)r.value.assign(kAsked);
        r.value_icon = app::hd::IconId::Saved;
    }
    return r;
}

Transition HdMediaPlan::SaveMemoryRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SaveMemoryRow);
    return plan_.save_memory_();
}

}
