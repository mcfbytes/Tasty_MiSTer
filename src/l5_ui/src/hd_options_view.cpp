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
#include "ui/options_model.h"
#include "ui/options_surface.h"
#include "ui/ui_event.h"
#include "infra/tally.h"

namespace mister::ui {

HdOptionsView::HdOptionsView(IOptionsSurface& surface, const HdOptionsSpec& spec) noexcept
    : surface_(surface),
      spec_(spec),
      list_(make_list_()) {
    TASTY_SEAT_BODY(HdOptionsView);
}

HdOptionsView::~HdOptionsView() = default;

std::unique_ptr<HdListPage> HdOptionsView::make_list_() {
    const PageArg key{surface_.model().page()};
    IValueSheet& sheet = *this;
    return std::make_unique<HdListPage>(
        std::make_unique<HdOptionsPlan>(surface_, spec_, session_, sheet),
        key,
        spec_.memory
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

void HdOptionsView::on_model_rebuilt() {
    TASTY_SEAT_BODY(HdOptionsView);
    rebuild_();
}

void HdOptionsView::on_table(const proto::ItemTable& table) noexcept {
    TASTY_SEAT_BODY(HdOptionsView);
    session_.table = infra::OptRef<const proto::ItemTable>{table};
}

void HdOptionsView::on_enter(const Entry& entry) {
    TASTY_SEAT_BODY(HdOptionsView);
    session_.ctx = infra::OptRef<PageContext>{entry.ctx};
    session_.core = std::string{entry.core};
    session_.conf_gen = entry.conf_gen;
    rebuild_();
}

void HdOptionsView::rebuild_() {
    retire_(std::move(parked_));
    sheet_ask_ = std::nullopt;
    sheet_done_ = false;
    retire_(std::move(list_));
    list_ = make_list_();
}

void HdOptionsView::retire_(std::unique_ptr<HdListPage> list) {
    if (list)
        retired_.push_back(std::move(list));
}

void HdOptionsView::bury_() {
    for (const std::unique_ptr<HdListPage>& old : retired_)
        retired_refusals_.add(old->refusals());
    retired_.clear();
}

void HdOptionsView::open_sheet(const OptionItem& item) {
    TASTY_SEAT_BODY(HdOptionsView);
    sheet_ask_ = infra::OptRef<const OptionItem>{item};
}

void HdOptionsView::close_sheet() {
    TASTY_SEAT_BODY(HdOptionsView);
    sheet_done_ = true;
}

void HdOptionsView::settle_() {
    if (sheet_done_ && parked_) {
        retired_refusals_.add(list_->refusals());
        list_ = std::move(parked_);
    }
    sheet_done_ = false;
    if (sheet_ask_ && !parked_) {
        const PageArg key{surface_.model().page()};
        parked_ = std::move(list_);
        IValueSheet& sheet = *this;
        list_ = std::make_unique<HdListPage>(
            std::make_unique<HdValueSheetPlan>(surface_, *sheet_ask_, sheet),
            key,
            spec_.memory
        );
    }
    sheet_ask_ = std::nullopt;
}

bool HdOptionsView::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(HdOptionsView);
    return list_->walk(out);
}

Transition HdOptionsView::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(HdOptionsView);
    bury_();

    const bool back = ev.buttons.intersects({UiEvent::PadBack})
        || (ev.buttons.intersects({UiEvent::Back}) && !ev.buttons.intersects({UiEvent::Menu}));
    if (parked_ && back) {
        close_sheet();
        settle_();
        return Transition{};
    }
    const Transition t = list_->handle(ev);
    settle_();
    return t;
}

MenuMask HdOptionsView::mask() const {
    TASTY_SEAT_BODY(HdOptionsView);
    return list_->mask();
}

void HdOptionsView::set_selection(RowIndex i) {
    TASTY_SEAT_BODY(HdOptionsView);
    list_->set_selection(i);
}

RowIndex HdOptionsView::selection() const {
    TASTY_SEAT_BODY(HdOptionsView);
    return list_->selection();
}

bool HdOptionsView::empty() const {
    TASTY_SEAT_BODY(HdOptionsView);
    return (parked_ ? *parked_ : *list_).empty();
}

infra::Tally HdOptionsView::refusals() const noexcept {
    TASTY_SEAT_BODY(HdOptionsView);
    const infra::Tally parked = parked_ ? parked_->refusals() : infra::Tally{};
    infra::Tally out = retired_refusals_.sum(list_->refusals()).sum(parked);
    for (const std::unique_ptr<HdListPage>& old : retired_)
        out = out.sum(old->refusals());
    return out;
}

}
