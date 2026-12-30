// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_choice_list_plan.h"

#include <algorithm>

#include "app/ui_request.h"
#include "infra/tally.h"
#include "ui/core_port.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

constexpr std::string_view kTitle = "Choose";

}

HdChoiceListState::HdChoiceListState() : title_(kTitle) {
    TASTY_SEAT_BODY(HdChoiceListState);
}

HdChoiceListPlan::HdChoiceListPlan(const HdPlanInputs& in) : HdRowPlan<HdChoiceListState>() {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    const app::LoadChoiceAsk* asked = in.at.ctx.core.choice();
    if (asked == nullptr || asked->offered().empty())
        return;
    state_.ask_ = *asked;
    in.at.ctx.core.opened(state_.ask_.asked);
    if (!state_.ask_.title.empty())
        state_.title_ = state_.ask_.title.view();
    const std::span<const app::LoadChoiceAsk::Label> offered = state_.ask_.offered();
    for (std::size_t place = 0; place < offered.size(); ++place)
        list_.add(std::make_unique<HdChoiceListState::ChoiceRow>(cores::LoadChoice::at(place)));
}

PageId HdChoiceListPlan::id() const {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return PageId::HdChoiceList;
}

std::string_view HdChoiceListPlan::title() const {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return state_.title_;
}

infra::Tally HdChoiceListPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return state_.refusals_;
}

Transition HdChoiceListState::pick_(cores::LoadChoice choice, PageCall& at) {
    const app::UiRequest::LoadFile again{
        .index = ask_.index,
        .choice = choice,
        .item = ask_.item,
        .scope = ask_.scope,
        .path = ask_.path
    };
    if (!push_ask(at.ctx.ui_requests, again))
        refusals_.add();
    return Transition::pop();
}

app::hd::PageDescription::Row HdChoiceListState::ChoiceRow::describe(
    const HdChoiceListState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(ChoiceRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    if (const auto label = choice_.among(s.ask_.offered()))
        (void)r.label.assign(label->view());
    return r;
}

Transition HdChoiceListState::ChoiceRow::select(HdChoiceListState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ChoiceRow);
    return s.pick_(choice_, cx.at);
}

}
