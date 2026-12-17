// SPDX-License-Identifier: GPL-3.0-or-later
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

bool HdVideoProcPlan::DeskRow::shown() const {
    TASTY_SEAT_BODY(DeskRow);
    if (id_ == FilterRow::Id::Reset && !plan_.reset_ask_.shown())
        return false;
    return plan_.desk_().has_value();
}

Row HdVideoProcPlan::DeskRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(DeskRow);
    return FilterRow::of(id_).describe(FilterRow::reading(plan_.desk_()));
}

Transition HdVideoProcPlan::DeskRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(DeskRow);
    return plan_.select_(id_, cx);
}

Transition HdVideoProcPlan::DeskRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(DeskRow);
    plan_.step_(id_, dir);
    return Transition{};
}

HdVideoProcPlan::HdVideoProcPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      desk_ref_(in.ctx.filters),
      reset_ask_(
          HdAskRow::Spec{
              .label = FilterRow::of(FilterRow::Id::Reset).label(),
              .body = kResetBody,
              .action = reset_action_,
              .confirm = in.ctx.launches.confirm
          }
      ) {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    (void)title_.assign(kTitle);
    if (const std::string_view core = in.items.core_name(); !core.empty()) {
        (void)title_.append(kCoreSeparator);
        (void)title_.append(core);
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
    deskrows_.reserve(kIds.size());
    for (const FilterRow::Id id : kIds)
        deskrows_.emplace_back(*this, id);
    for (DeskRow& r : deskrows_)
        refs_.emplace_back(r);
}

HdVideoProcPlan::~HdVideoProcPlan() = default;

PageId HdVideoProcPlan::id() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return PageId::HdVideoProc;
}

std::string_view HdVideoProcPlan::title() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return title_.view();
}

std::span<const std::reference_wrapper<IRow>> HdVideoProcPlan::rows() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return refs_;
}

infra::Tally HdVideoProcPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return refusals_;
}

infra::OptRef<app::VideoFilterDesk> HdVideoProcPlan::desk_() const noexcept {
    if (!desk_ref_ || !desk_ref_->available())
        return {};
    return desk_ref_;
}

void HdVideoProcPlan::step_(FilterRow::Id id, CycleDir dir) {
    const infra::OptRef<Desk> d = desk_();
    const FilterRow& row = FilterRow::of(id);
    if (!d || row.greyed(FilterRow::reading(d))) {
        refusals_.add();
        return;
    }
    row.step(*d, dir);
}

Transition HdVideoProcPlan::select_(FilterRow::Id id, const RowCx& cx) {
    const infra::OptRef<Desk> d = desk_();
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
    if (!ctx_.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    req->host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
    picking_ = id;
    return ctx_.launches.browser->open(PageId::Browser, std::move(*req));
}

Transition HdVideoProcPlan::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    const infra::OptRef<Desk> d = desk_();
    if (!d) {
        refusals_.add();
        return Transition::pop();
    }
    if (!FilterRow::of(picking_).store(*d, path))
        refusals_.add();
    return Transition::pop();
}

Transition HdVideoProcPlan::ResetAction::on_yes() {
    TASTY_SEAT_BODY(ResetAction);
    const infra::OptRef<Desk> d = plan_.desk_();
    if (!d) {
        plan_.refusals_.add();
    } else {
        (void)FilterRow::of(FilterRow::Id::Reset).select(*d);
    }
    return Transition::pop();
}

Transition HdVideoProcPlan::on_cancel() {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return Transition::pop();
}

}
