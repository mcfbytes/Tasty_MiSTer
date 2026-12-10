// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_value_sheet_plan.h"

#include <string>

#include "infra/opt_ref.h"
#include "ui/hd_label.h"
#include "ui/option_host.h"
#include "ui/option_item.h"
#include "ui/options_surface.h"
#include "ui/row_cx.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kCurrentValue = "Current";

}

HdValueSheetPlan::HdValueSheetPlan(
    IOptionsSurface& surface,
    const OptionItem& item,
    IValueSheet& sheet
)
    : surface_(surface),
      item_(item),
      sheet_(sheet),
      title_(hd_label(item.label)) {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    const proto::FieldCount fits = item_.bits.slots();
    const proto::FieldCount listed = proto::FieldCount::saturating(item_.values.size());
    values_.reserve(item_.values.size());
    proto::FieldValue at{};
    RowIndex row{};
    for (const std::string& label : item_.values) {
        if (!fits.holds(at))
            break;
        if (!label.empty()) {
            const RowKey key = RowKey::in_space(RowKeySpace::Item, RowKey::Ordinal::of_row(row));
            values_.emplace_back(*this, at, label, key);
            row += kOneRow;
        }
        at = at.cycled_forward(listed);
    }
    refs_.reserve(values_.size());
    for (ValueRow& r : values_)
        refs_.emplace_back(r);
}

proto::FieldValue HdValueSheetPlan::current_() const {
    return surface_.field(item_.bits);
}

Transition HdValueSheetPlan::pick_(proto::FieldValue value) {
    surface_.write_status(item_.bits, value);
    sheet_.close_sheet();
    return Transition{};
}

PageId HdValueSheetPlan::id() const {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    return PageId::HdCoreSettings;
}

std::string_view HdValueSheetPlan::title() const {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    return title_;
}

std::span<const std::reference_wrapper<IRow>> HdValueSheetPlan::rows() const {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    return refs_;
}

RowCx HdValueSheetPlan::row_cx() const {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    return RowCx{.host = infra::OptRef<IOptionHost>{surface_}};
}

std::optional<RowKey> HdValueSheetPlan::preferred_focus() const noexcept {
    TASTY_SEAT_BODY(HdValueSheetPlan);
    const proto::FieldValue now = current_();
    for (const ValueRow& r : values_) {
        if (r.value() == now)
            return r.key();
    }
    return std::nullopt;
}

std::optional<RowKey> HdValueSheetPlan::ValueRow::key() const {
    TASTY_SEAT_BODY(ValueRow);
    return key_;
}

Row HdValueSheetPlan::ValueRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ValueRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(label_);
    if (plan_.current_() == value_)
        (void)r.value.assign(kCurrentValue);
    return r;
}

Transition HdValueSheetPlan::ValueRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ValueRow);
    return plan_.pick_(value_);
}

}
