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

HdChoiceListPlan::HdChoiceListPlan(const HdPlanInputs& in) : ctx_(in.ctx), title_(kTitle) {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    if (!ctx_.core)
        return;
    const app::LoadChoiceAsk* asked = ctx_.core->choice();
    if (asked == nullptr || asked->offered().empty())
        return;
    ask_ = *asked;
    ctx_.core->opened(ask_.asked);
    if (!ask_.title.empty())
        title_ = ask_.title.view();
    const std::span<const app::LoadChoiceAsk::Label> offered = ask_.offered();
    rows_.reserve(offered.size());
    for (std::size_t place = 0; place < offered.size(); ++place)
        rows_.emplace_back(*this, cores::LoadChoice::at(place), offered[place].view());
    refs_.reserve(rows_.size());
    for (ChoiceRow& r : rows_)
        refs_.emplace_back(r);
}

PageId HdChoiceListPlan::id() const {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return PageId::HdChoiceList;
}

std::string_view HdChoiceListPlan::title() const {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return title_;
}

std::span<const std::reference_wrapper<IRow>> HdChoiceListPlan::rows() const {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return refs_;
}

infra::Tally HdChoiceListPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return refusals_;
}

infra::Tally HdChoiceListPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdChoiceListPlan);
    return published_;
}

Transition HdChoiceListPlan::pick_(cores::LoadChoice choice) {
    const app::UiRequest::LoadFile again{
        .index = ask_.index,
        .choice = choice,
        .item = ask_.item,
        .scope = ask_.scope,
        .path = ask_.path
    };
    if (!push_ask(ctx_.ui_requests, again)) {
        refusals_.add();
    } else {
        published_.add();
    }
    return Transition::pop();
}

app::hd::PageDescription::Row HdChoiceListPlan::ChoiceRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ChoiceRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    (void)r.label.assign(label_);
    return r;
}

Transition HdChoiceListPlan::ChoiceRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ChoiceRow);
    return plan_.pick_(choice_);
}

}
