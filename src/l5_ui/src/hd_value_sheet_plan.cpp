// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_value_sheet_plan.h"

#include <memory>
#include <string>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "ui/hd_label.h"
#include "ui/option_host.h"
#include "ui/option_item.h"
#include "ui/options_lend.h"
#include "ui/options_model.h"
#include "ui/options_surface.h"
#include "ui/row_cx.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

}

HdValueSheetPlan::HdValueSheetPlan(RowIndex item, const PageView& at) {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    if (!at.desk)
        return;
    const auto found = RowSpan<const std::unique_ptr<OptionItem>>{at.desk->model().items()}.find(
        item
    );
    if (!found)
        return;
    const OptionItem& option = **found;
    state_.bits_ = option.bits;
    state_.title_ = hd_label(option.label);
    const proto::FieldCount fits = option.bits.slots();
    const proto::FieldCount listed = proto::FieldCount::saturating(option.values.size());
    proto::FieldValue value{};
    RowIndex row{};
    for (const std::string& label : option.values) {
        if (!fits.holds(value))
            break;
        if (!label.empty()) {
            const RowKey key = RowKey::in_space(RowKeySpace::Item, RowKey::Ordinal::of_row(row));
            state_.choices_.push_back(HdSheetState::Choice{.value = value, .key = key});
            list_.add(std::make_unique<HdSheetState::ValueRow>(value, label, key));
            row += kOneRow;
        }
        value = value.cycled_forward(listed);
    }
}

proto::FieldValue HdSheetState::current_(const PageView& at) const {
    return at.desk ? at.desk->field(bits_, at) : proto::FieldValue{};
}

Transition HdSheetState::pick_(proto::FieldValue value, PageCall& at) {
    if (!at.options)
        return Transition{};
    at.options->desk.write_status(bits_, value, at);
    at.options->sheet.close = true;
    return Transition{};
}

PageId HdValueSheetPlan::id() const {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    return PageId::HdCoreSettings;
}

std::string_view HdValueSheetPlan::title() const {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    return state_.title_;
}

std::optional<RowKey> HdValueSheetPlan::preferred_focus(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    const proto::FieldValue now = state_.current_(at);
    for (const HdSheetState::Choice& c : state_.choices_) {
        if (c.value == now)
            return c.key;
    }
    return std::nullopt;
}

std::optional<RowKey> HdSheetState::ValueRow::key() const {
    TASTY_SEAT_BODY(ValueRow);
    return key_;
}

Row HdSheetState::ValueRow::describe(const HdSheetState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(ValueRow);
    Row r = Row::of(RowKind::Value, label_);
    if (s.current_(cx.at) == value_)
        (void)r.value.assign(Row::kInForce);
    return r;
}

Transition HdSheetState::ValueRow::select(HdSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ValueRow);
    return s.pick_(value_, cx.at);
}

}
