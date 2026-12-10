// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_mt32pi_plan.h"

#include "proto/types.h"
#include "ui/core_cell_mirror.h"
#include "ui/hd_plan_inputs.h"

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

HdMt32PiPlan::HdMt32PiPlan(const HdPlanInputs& in)
    : table_(
          HdTableRows::Spec{
              .ctx = in.ctx,
              .table = option_table_of(in),
              .page = mt32_page_of(in),
              .env = in.env,
              .mt32_present = in.env.hdmask.intersects(kMt32Present)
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

infra::Tally HdMt32PiPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.refusals();
}

}
