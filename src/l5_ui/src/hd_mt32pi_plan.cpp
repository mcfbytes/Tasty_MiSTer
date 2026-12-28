// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_mt32pi_plan.h"

#include "app/hd/page_description.h"
#include "proto/types.h"
#include "ui/build_env.h"
#include "ui/core_cell_mirror.h"
#include "ui/hd_plan_inputs.h"
#include "ui/synth_reading.h"

namespace mister::ui {
namespace {

proto::SubmenuNo mt32_page_of(const HdPlanInputs& in) noexcept {
    return in.arg.submenu_or_root().value_or(proto::kRootSubmenu);
}

infra::OptRef<const app::OptionTable> option_table_of(const HdPlanInputs& in) noexcept {
    if (!in.mirror || mt32_page_of(in) == proto::kRootSubmenu)
        return {};
    return infra::OptRef<const app::OptionTable>{in.mirror->option_table()};
}

}

void HdMt32PiPlan::CurrentRow::reports(proto::OsdMask mask) noexcept {
    TASTY_SEAT_BODY(CurrentRow);
    mask_ = mask;
}

app::hd::PageDescription::Row HdMt32PiPlan::CurrentRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(CurrentRow);
    app::hd::PageDescription::Row r = app::hd::PageDescription::Row::of(
        app::hd::PageDescription::RowKind::Value,
        "Current Config"
    );
    (void)r.value.assign(synth_reading(mask_));
    return r;
}

Transition HdMt32PiPlan::CurrentRow::select(const RowCx&) {
    TASTY_SEAT_BODY(CurrentRow);
    return Transition{};
}

HdMt32PiPlan::HdMt32PiPlan(const HdPlanInputs& in)
    : current_(in.env.hdmask),
      table_(
          HdTableRows::Spec{
              .ctx = in.ctx,
              .table = option_table_of(in),
              .page = mt32_page_of(in),
              .env = in.env,
              .mt32_present = in.env.hdmask.intersects(kMt32Present),
              .readout = infra::OptRef<IRow>{current_}
          }
      ) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
}

PageId HdMt32PiPlan::id() const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return PageId::Mt32Pi;
}

std::string_view HdMt32PiPlan::title() const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return "MT32-pi";
}

std::span<const std::reference_wrapper<IRow>> HdMt32PiPlan::rows() const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.rows();
}

infra::OptRef<IHdRewalk> HdMt32PiPlan::rewalker() {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return infra::OptRef<IHdRewalk>{*this};
}

void HdMt32PiPlan::rewalk(const proto::ItemTable&, const BuildEnv& env) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    current_.reports(env.hdmask);
}

infra::Tally HdMt32PiPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.refusals();
}

}
