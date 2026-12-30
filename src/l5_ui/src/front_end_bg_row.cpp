// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/front_end_bg_row.h"

#include "app/front_end_status.h"
#include "ui/page_context.h"
#include "ui/transition.h"

namespace mister::ui {

using app::hd::FrontEndBg;

std::string_view front_end_bg_label(FrontEndBg bg) noexcept {
    switch (bg) {
        case FrontEndBg::None:
            return "Noise";
        case FrontEndBg::Wallpaper:
            return "Wallpaper";
        case FrontEndBg::HBars1:
            return "Horizontal bars 1";
        case FrontEndBg::HBars2:
            return "Horizontal bars 2";
        case FrontEndBg::VBars1:
            return "Vertical bars 1";
        case FrontEndBg::VBars2:
            return "Vertical bars 2";
        case FrontEndBg::Spectrum:
            return "Spectrum";
        case FrontEndBg::Black:
            return "Black";
    }
    return {};
}

std::optional<RowKey> FrontEndBgRow::key() const {
    TASTY_SEAT_BODY(FrontEndBgRow);
    return front_end_bg_row_key();
}

app::hd::PageDescription::Row FrontEndBgRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(FrontEndBgRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(kFrontEndBgTitle);
    row.enabled = door_.why(cx.at).empty();
    row.steps = row.enabled;
    if (row.enabled)
        (void)row.value.assign(front_end_bg_label(door_.chosen(cx.at)));
    return row;
}

Transition FrontEndBgRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(FrontEndBgRow);
    if (!door_.why(cx.at.view()).empty())
        return Transition{};
    return Transition::push(PageId::HdBackgroundSheet);
}

Transition FrontEndBgRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(FrontEndBgRow);
    if (!door_.why(cx.at.view()).empty())
        return Transition{};
    const proto::FieldValue now = app::hd::field_value_of(door_.chosen(cx.at.view()));
    const proto::FieldCount slots = app::kFrontEndBgField.slots();
    const proto::FieldValue next = dir == CycleDir::Next ? now.cycled_forward(slots)
                                                         : now.cycled_back(slots);
    (void)door_.choose(app::hd::front_end_bg_of(next), cx.at);
    return Transition{};
}

}
