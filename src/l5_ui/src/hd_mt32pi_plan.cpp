// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_mt32pi_plan.h"

#include "app/hd/page_description.h"
#include "proto/types.h"
#include "ui/build_env.h"
#include "ui/hd_plan_inputs.h"
#include "ui/synth_reading.h"

namespace mister::ui {
namespace {

proto::SubmenuNo mt32_page_of(const HdPlanInputs& in) noexcept {
    return in.arg.submenu_or_root().value_or(proto::kRootSubmenu);
}

std::optional<proto::SubmenuNo> drawn_page_of(const HdPlanInputs& in) noexcept {
    const proto::SubmenuNo page = mt32_page_of(in);
    return page == proto::kRootSubmenu ? std::nullopt : std::optional{page};
}

}

HdMt32PiPlan::HdMt32PiPlan(const HdPlanInputs& in)
    : table_(
          HdTableRows::Spec{
              .page = drawn_page_of(in),
              .env = in.env,
              .mt32_present = in.env.hdmask.intersects(kMt32Present),
              .readout = HdTableRows::
                  Readout{.label = "Current Config", .value = synth_reading(in.env.hdmask)}
          },
          in.at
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

RowCount HdMt32PiPlan::row_count() const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.row_count();
}

bool HdMt32PiPlan::row_shown(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.row_shown(i, at);
}

std::optional<RowKey> HdMt32PiPlan::row_key(RowIndex i) const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.row_key(i);
}

app::hd::PageDescription::Row HdMt32PiPlan::row_describe(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.row_describe(i, at);
}

Transition HdMt32PiPlan::row_select(RowIndex i, PageCall& at) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.row_select(i, at);
}

Transition HdMt32PiPlan::row_step(RowIndex i, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.row_step(i, dir, at);
}

std::optional<Transition> HdMt32PiPlan::row_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.row_answer(answer, at);
}

infra::OptRef<IHdRewalk> HdMt32PiPlan::rewalker() {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return infra::OptRef<IHdRewalk>{*this};
}

void HdMt32PiPlan::rewalk(const proto::ItemTable&, const BuildEnv& env, PageCall&) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    table_.set_readout(synth_reading(env.hdmask));
}

infra::Tally HdMt32PiPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.refusals();
}

std::optional<Transition> HdMt32PiPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.answer(answer, at);
}

}
