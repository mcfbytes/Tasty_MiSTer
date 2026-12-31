// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_options_view.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "ui/hd_focus_memory.h"
#include "ui/hd_list_page.h"
#include "ui/hd_options_plan.h"
#include "ui/hd_value_sheet_plan.h"
#include "ui/options_lend.h"
#include "ui/sheet_move.h"
#include "ui/options_model.h"
#include "ui/options_surface.h"
#include "ui/ui_event.h"
#include "infra/tally.h"

namespace mister::ui {

namespace {

struct LentCall {
    LentCall(IOptionsSurface& desk, PageCall at) : lend{desk}, call(std::move(at)) {
        call.options = infra::OptRef<OptionsLend>{lend};
    }

    LentCall(const LentCall&) = delete;
    LentCall& operator=(const LentCall&) = delete;

    OptionsLend lend;
    PageCall call;
};

PageView lent_view(const IOptionsSurface& desk, const PageView& at) {
    PageView out = at;
    out.desk = infra::OptRef<const IOptionsSurface>{desk};
    return out;
}

}

HdOptionsView::HdOptionsView(const HdOptionsSpec& spec, IOptionsSurface& desk, PageCall& at)
    : spec_(spec),
      list_(make_list_(desk, at)) {
    TASTY_SEAT_BODY(HdOptionsView);
}

HdOptionsView::~HdOptionsView() = default;

std::unique_ptr<HdListPage> HdOptionsView::make_list_(IOptionsSurface& desk, PageCall& at) {
    const PageArg key{desk.model().page()};
    LentCall lent(desk, at);
    return std::make_unique<HdListPage>(
        std::make_unique<HdOptionsPlan>(spec_, session_, lent.call),
        key,
        lent.call.view()
    );
}

PageId HdOptionsView::id() const {
    TASTY_SEAT_BODY(HdOptionsView);
    return PageId::HdCoreSettings;
}

BuildEnv HdOptionsView::walk_env(const BuildEnv& env) const {
    TASTY_SEAT_BODY(HdOptionsView);
    BuildEnv out = env;
    out.flat = false;

    if (out.manual.empty() && !spec_.manual.empty()) {
        out.manual = spec_.manual;
        out.manual_available = true;
    }
    return out;
}

void HdOptionsView::on_model_rebuilt(IOptionsSurface& desk, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsView);
    rebuild_(desk, at);
}

void HdOptionsView::on_table(const proto::ItemTable& table) noexcept {
    TASTY_SEAT_BODY(HdOptionsView);
    session_.table = infra::OptRef<const proto::ItemTable>{table};
}

void HdOptionsView::on_enter(const Entry& entry, IOptionsSurface& desk, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsView);
    session_.entered = true;
    session_.core = std::string{entry.core};
    session_.conf_gen = entry.conf_gen;
    rebuild_(desk, at);
}

void HdOptionsView::rebuild_(IOptionsSurface& desk, PageCall& at) {
    const AskId open = (parked_ ? parked_ : list_)->held_ask();
    drop_(parked_);
    drop_(list_);
    list_ = make_list_(desk, at);
    list_->hold_ask(open);
}

void HdOptionsView::drop_(std::unique_ptr<HdListPage>& list) {
    if (!list)
        return;
    retired_refusals_.add(list->refusals());
    list.reset();
}

std::optional<Transition> HdOptionsView::answer(
    const PopupAnswer& answer,
    IOptionsSurface& desk,
    PageCall& at
) {
    TASTY_SEAT_BODY(HdOptionsView);
    LentCall lent(desk, at);
    return list_->on_answer(answer, lent.call);
}

void HdOptionsView::settle_(const SheetMove& move, const IOptionsSurface& desk, PageCall& at) {
    if (move.close && parked_) {
        retired_refusals_.add(list_->refusals());
        list_ = std::move(parked_);
    }
    if (move.open && !parked_) {
        const PageArg key{desk.model().page()};
        parked_ = std::move(list_);
        list_ = std::make_unique<HdListPage>(
            std::make_unique<HdValueSheetPlan>(*move.open, at.view()),
            key,
            at.view()
        );
    }
}

bool HdOptionsView::walk(PageWalk& out, const IOptionsSurface& desk, const PageView& at) const {
    TASTY_SEAT_BODY(HdOptionsView);
    return list_->walk(out, lent_view(desk, at));
}

Transition HdOptionsView::handle(const UiEvent& ev, IOptionsSurface& desk, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsView);

    const bool back = ev.buttons.intersects({UiEvent::PadBack})
        || (ev.buttons.intersects({UiEvent::Back}) && !ev.buttons.intersects({UiEvent::Menu}));
    LentCall lent(desk, at);
    if (parked_ && back) {
        settle_(SheetMove{.close = true}, desk, lent.call);
        return Transition{};
    }
    const Transition t = list_->handle(ev, lent.call);
    settle_(lent.lend.sheet, desk, lent.call);
    return t;
}

MenuMask HdOptionsView::mask(const IOptionsSurface& desk, const PageView& at) const {
    TASTY_SEAT_BODY(HdOptionsView);
    return list_->mask(lent_view(desk, at));
}

void HdOptionsView::set_selection(RowIndex i, IOptionsSurface& desk, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsView);
    LentCall lent(desk, at);
    list_->set_selection(i, lent.call);
}

RowIndex HdOptionsView::selection() const {
    TASTY_SEAT_BODY(HdOptionsView);
    return list_->selection();
}

bool HdOptionsView::empty(const IOptionsSurface& desk, const PageView& at) const {
    TASTY_SEAT_BODY(HdOptionsView);
    return (parked_ ? *parked_ : *list_).empty(lent_view(desk, at));
}

infra::Tally HdOptionsView::refusals() const noexcept {
    TASTY_SEAT_BODY(HdOptionsView);
    const infra::Tally parked = parked_ ? parked_->refusals() : infra::Tally{};
    return retired_refusals_.sum(list_->refusals()).sum(parked);
}

}
