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

HdMediaState::HdMediaState(const HdPlanInputs& in) : front_end_(in.front_end), facts_(in.facts) {
    TASTY_SEAT_BODY(HdMediaState);
}

HdMediaPlan::HdMediaPlan(const HdPlanInputs& in) : HdRowPlan<HdMediaState>(in) {
    TASTY_SEAT_BODY(HdMediaPlan);
    walk_(in.at.menu.items, in.env, in.at);
}

void HdMediaPlan::walk_(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    TASTY_SEAT_BODY(HdMediaPlan);
    list_.clear();
    state_.conf_gen_ = env.conf_gen;
    state_.save_.reset();
    if (state_.page0_.run(table, env, !state_.front_end_, state_.facts_, at)) {
        const std::span<const OptionItem* const> slots = state_.page0_.placer().slots();
        for (std::size_t i = 0; i < slots.size(); ++i) {
            const std::optional<proto::FileRowId> row = slots[i]->file_row();
            if (!row)
                continue;
            list_.add(std::make_unique<HdMediaState::SlotRow>(RowIndex::truncating(i), *row));
        }
        const std::optional<proto::SaveTrigger> save = proto::find_save_trigger(table);
        if (save && save->usable(table, env.hdmask))
            state_.save_ = save;
    }
    list_.add(std::make_unique<HdMediaState::SaveMemoryRow>());
}

infra::OptRef<IHdRewalk> HdMediaPlan::rewalker() {
    TASTY_SEAT_BODY(HdMediaPlan);
    return infra::OptRef<IHdRewalk>{static_cast<IHdRewalk&>(*this)};
}

void HdMediaPlan::rewalk(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    TASTY_SEAT_BODY(HdMediaPlan);
    walk_(table, env, at);
}

PageId HdMediaPlan::id() const {
    TASTY_SEAT_BODY(HdMediaPlan);
    return PageId::HdMedia;
}

std::string_view HdMediaPlan::title() const {
    TASTY_SEAT_BODY(HdMediaPlan);
    return "Media";
}

infra::Tally HdMediaPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdMediaPlan);
    return state_.refusals_;
}

app::hd::PageDescription::Row HdMediaState::slot_row_(
    const OptionItem& it,
    proto::FileRowId row,
    const PageView& at
) const {
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    std::string label = hd_label(it.label);
    const std::optional<app::SlotHolding> held = at.ctx.core.holding(row, conf_gen_);
    if (held && held->source == app::SlotSource::Start)
        label.append(kBootFile);
    (void)r.label.assign(label);
    if (held && held->source != app::SlotSource::Empty && !held->name.empty()) {
        (void)r.value.assign(held->name.view());
        return r;
    }

    const std::string_view path = at.menu.now_playing.path_of(row);
    (void)r.value.assign(path.empty() ? kNothing : infra::basename(path));
    return r;
}

Transition HdMediaState::save_memory_(PageCall& at) {
    if (!save_)
        return Transition{};
    const app::UiRequest::ResetCore ask{.edge = save_->edge(), .scope = app::CoreScope{conf_gen_}};
    if (!push_ask(at.ctx.ui_requests, ask)) {
        refusals_.add();
        return Transition{};
    }
    save_asked_ = true;
    return Transition{};
}

std::optional<RowKey> HdMediaState::SlotRow::key() const {
    TASTY_SEAT_BODY(SlotRow);

    return slot_row_key(row_);
}

app::hd::PageDescription::Row HdMediaState::SlotRow::describe(
    const HdMediaState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(SlotRow);
    return s.slot_row_(
        *RowSpan<const OptionItem* const>{s.page0_.placer().slots()}[slot_],
        row_,
        cx.at
    );
}

Transition HdMediaState::SlotRow::select(HdMediaState&, const RowCx&) {
    TASTY_SEAT_BODY(SlotRow);
    return Transition::push(PageId::HdSlotSheet, PageArg{row_});
}

bool HdMediaState::SaveMemoryRow::shown(const HdMediaState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(SaveMemoryRow);
    return s.save_.has_value() && cx.at.ctx.ui_requests.has_value();
}

app::hd::PageDescription::Row HdMediaState::SaveMemoryRow::describe(
    const HdMediaState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(SaveMemoryRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    (void)r.label.assign(kSaveMemory);
    if (s.save_asked_) {
        (void)r.value.assign(kAsked);
        r.value_icon = app::hd::IconId::Saved;
    }
    return r;
}

Transition HdMediaState::SaveMemoryRow::select(HdMediaState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(SaveMemoryRow);
    return s.save_memory_(cx.at);
}

}
