// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/opt_ref.h"
#include "ui/hd_video_proc_plan.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "proto/item_table.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/confirm_launch.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;

constexpr std::string_view kTitle = "Video processing";
constexpr std::string_view kCoreSeparator = ": ";
constexpr std::array<std::string_view, 2> kResetBody{
    "Reset the filters, gamma and",
    "shadow mask to their defaults?",
};

}

bool HdVideoProcState::DeskRow::shown(const HdVideoProcState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(DeskRow);
    if (id_ == FilterRow::Id::Reset && !s.reset_ask_.shown(cx))
        return false;
    return s.desk_(cx.at).has_value();
}

Row HdVideoProcState::DeskRow::describe(const HdVideoProcState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(DeskRow);
    return FilterRow::of(id_).describe(FilterRow::reading(s.desk_(cx.at)));
}

Transition HdVideoProcState::DeskRow::select(HdVideoProcState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(DeskRow);
    return s.select_(id_, cx, cx.at);
}

Transition HdVideoProcState::DeskRow::step(HdVideoProcState& s, CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(DeskRow);
    s.step_(id_, dir, cx.at);
    return Transition{};
}

HdVideoProcState::HdVideoProcState(const HdPlanInputs& in)
    : reset_ask_(
          HdAskRow::Spec{
              .label = FilterRow::of(FilterRow::Id::Reset).label(),
              .body = kResetBody,
              .offered = in.at.ctx.launches.confirm.has_value()
          }
      ) {
    TASTY_SEAT_BODY(HdVideoProcState);
}

HdVideoProcPlan::HdVideoProcPlan(const HdPlanInputs& in) : HdRowPlan<HdVideoProcState>(in) {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    (void)state_.title_.assign(kTitle);
    if (const std::string_view core = in.at.menu.items.core_name(); !core.empty()) {
        (void)state_.title_.append(kCoreSeparator);
        (void)state_.title_.append(core);
    }
    constexpr std::array<FilterRow::Id, 14> kIds{
        FilterRow::Id::Preset,
        FilterRow::Id::HorzMode,
        FilterRow::Id::HorzFile,
        FilterRow::Id::VertMode,
        FilterRow::Id::VertFile,
        FilterRow::Id::ScanMode,
        FilterRow::Id::ScanFile,
        FilterRow::Id::IntlMode,
        FilterRow::Id::IntlFile,
        FilterRow::Id::Gamma,
        FilterRow::Id::GammaFile,
        FilterRow::Id::Mask,
        FilterRow::Id::MaskFile,
        FilterRow::Id::Reset,
    };
    for (const FilterRow::Id id : kIds)
        list_.add(std::make_unique<HdVideoProcState::DeskRow>(id));
}

HdVideoProcPlan::~HdVideoProcPlan() = default;

PageId HdVideoProcPlan::id() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return PageId::HdVideoProc;
}

std::string_view HdVideoProcPlan::title() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return state_.title_.view();
}

infra::Tally HdVideoProcPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return state_.refusals_;
}

infra::OptRef<app::VideoFilterDesk> HdVideoProcState::desk_(const PageView& at) const noexcept {
    if (!at.ctx.filters || !at.ctx.filters->available())
        return {};
    return at.ctx.filters;
}

void HdVideoProcState::step_(FilterRow::Id id, CycleDir dir, PageCall& at) {
    const infra::OptRef<Desk> d = desk_(at.view());
    const FilterRow& row = FilterRow::of(id);
    if (!d || row.greyed(FilterRow::reading(d))) {
        refusals_.add();
        return;
    }
    row.step(*d, dir);
}

Transition HdVideoProcState::select_(FilterRow::Id id, const RowCx& cx, PageCall& at) {
    const infra::OptRef<Desk> d = desk_(at.view());
    if (!d)
        return Transition{};
    if (id == FilterRow::Id::Reset)
        return reset_ask_.select(cx);
    const FilterRow& row = FilterRow::of(id);
    if (row.greyed(FilterRow::reading(d))) {
        refusals_.add();
        return Transition{};
    }
    std::optional<BrowserSession::Request> req = row.select(*d);
    if (!req)
        return Transition{};
    if (!at.ctx.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    browsing_ = at.ctx.launches.browser->mint();
    req->ask = browsing_;
    picking_ = id;
    return at.ctx.launches.browser->open(PageId::Browser, std::move(*req));
}

Transition HdVideoProcState::on_picked(const BrowserEntry&, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(HdVideoProcState);
    const infra::OptRef<Desk> d = desk_(at.view());
    if (!d) {
        refusals_.add();
        return Transition::pop();
    }
    if (!FilterRow::of(picking_).store(*d, path))
        refusals_.add();
    return Transition::pop();
}

Transition HdVideoProcState::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(HdVideoProcState);
    return Transition::pop();
}

std::optional<Transition> HdVideoProcPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    if (const auto browsed = answer.answering<BrowseAnswer>(state_.browsing_))
        return deliver(*browsed, state_, at);
    const std::optional<bool> said = state_.reset_ask_.said(answer);
    if (!said)
        return std::nullopt;
    return *said ? state_.reset_yes_(at) : Transition::pop();
}

Transition HdVideoProcState::reset_yes_(PageCall& at) {
    TASTY_SEAT_BODY(HdVideoProcState);
    const infra::OptRef<Desk> d = desk_(at.view());
    if (!d) {
        refusals_.add();
    } else {
        (void)FilterRow::of(FilterRow::Id::Reset).select(*d);
    }
    return Transition::pop();
}

}
