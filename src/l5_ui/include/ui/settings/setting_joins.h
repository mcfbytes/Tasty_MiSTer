// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>

#include "infra/message_sum.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_traits.h"
#include "ui/settings/setting_choice.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_words.h"

namespace mister::ui::setting_joins {

template <class Row, std::size_t N>
consteval bool keyed_in_order(const std::array<Row, N>& rows) {
    for (std::size_t i = 0; i < N; ++i)
        if (infra::ordinal(rows[i].id) != i)
            return false;
    return true;
}

consteval bool every_drawn_key_has_one_layout_row() {
    for (const SettingPlacement& p : kSettingPlacements) {
        std::size_t seen = 0;
        for (const SettingLayoutRow& r : kSettingLayout)
            if (r.kind == SettingLayoutRow::Kind::Key && r.key == p.id)
                ++seen;
        const bool own_row = p.widget != SettingWidget::NoRow
            && p.shares_row_with == svc::SettingId::kCount;
        if (seen != (own_row ? 1u : 0u))
            return false;
    }
    return true;
}

consteval bool no_row_and_shared_keys_point_at_rows() {
    for (const SettingPlacement& p : kSettingPlacements) {
        if (p.widget == SettingWidget::NoRow) {
            if (p.successor == svc::SettingId::kCount)
                return false;
            if (placement_of(p.successor).widget == SettingWidget::NoRow)
                return false;
        } else if (p.successor != svc::SettingId::kCount) {
            return false;
        }
        if (p.shares_row_with != svc::SettingId::kCount
            && placement_of(p.shares_row_with).shares_row_with != svc::SettingId::kCount)
            return false;
    }
    return true;
}

consteval bool layout_is_grouped_and_parented() {
    for (std::size_t i = 0; i < kSettingLayout.size(); ++i) {
        const SettingLayoutRow& r = kSettingLayout[i];
        if (r.kind == SettingLayoutRow::Kind::Group && group_info(r.sub).parent != r.group)
            return false;
        for (std::size_t j = i + 1; j < kSettingLayout.size(); ++j)
            if (kSettingLayout[j].group == r.group && kSettingLayout[j - 1].group != r.group)
                return false;
    }
    return true;
}

consteval bool status_rows_are_drawn() {
    for (const SettingLayoutRow& r : kSettingLayout)
        if (r.kind == SettingLayoutRow::Kind::Status
            && group_info(r.group).drawn == SettingGroupInfo::Drawn::Unbuilt)
            return false;
    for (std::size_t s = 0; s < infra::ordinal(StatusSetting::kCount); ++s) {
        std::size_t seen = 0;
        for (const SettingLayoutRow& r : kSettingLayout)
            if (r.kind == SettingLayoutRow::Kind::Status && infra::ordinal(r.status) == s)
                ++seen;
        if (seen != 1u)
            return false;
    }
    return true;
}

consteval bool gated_rows_are_on_generic_pages() {
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.gate == RowGate::Always)
            continue;
        const bool gateable = r.kind == SettingLayoutRow::Kind::Page
            || r.kind == SettingLayoutRow::Kind::Status;
        if (!gateable || group_info(r.group).drawn != SettingGroupInfo::Drawn::Generic)
            return false;
    }
    return true;
}

consteval bool verb_and_view_rows_on_generic_pages() {
    for (const SettingLayoutRow& r : kSettingLayout) {
        const bool built_by_plan = r.kind == SettingLayoutRow::Kind::Verb
            || r.kind == SettingLayoutRow::Kind::View;
        if (built_by_plan && group_info(r.group).drawn != SettingGroupInfo::Drawn::Generic)
            return false;
    }
    return true;
}

consteval bool verbs_and_views_are_laid_out_once() {
    for (std::size_t v = 0; v < infra::ordinal(SettingVerb::kCount); ++v) {
        std::size_t seen = 0;
        for (const SettingLayoutRow& r : kSettingLayout)
            if (r.kind == SettingLayoutRow::Kind::Verb && infra::ordinal(r.verb) == v) {
                ++seen;
                if (r.label.empty())
                    return false;
            }
        if (seen != 1u)
            return false;
    }
    for (std::size_t i = 0; i < kSettingLayout.size(); ++i) {
        const SettingLayoutRow& r = kSettingLayout[i];
        if (r.kind != SettingLayoutRow::Kind::View)
            continue;
        if (r.pane == StatusPane::kCount || r.label.empty())
            return false;
        for (std::size_t j = i + 1; j < kSettingLayout.size(); ++j)
            if (kSettingLayout[j].kind == SettingLayoutRow::Kind::View
                && kSettingLayout[j].pane == r.pane)
                return false;
    }
    return true;
}

consteval bool every_generic_group_has_rows() {
    for (const SettingGroupInfo& g : kSettingGroups) {
        if (g.drawn != SettingGroupInfo::Drawn::Generic || g.specialised)
            continue;
        bool any = false;
        for (const SettingLayoutRow& r : kSettingLayout)
            any = any || r.group == g.group;
        if (!any)
            return false;
    }
    return true;
}

consteval bool words_fit() {
    for (const SettingWords& w : kSettingWords) {
        if (w.label.size() > kSettingLabelMax || w.help.size() > kSettingHelpMax)
            return false;
        if (placement_of(w.id).widget != SettingWidget::NoRow && w.label.empty())
            return false;
    }
    for (const SettingLayoutRow& r : kSettingLayout)
        if (r.label.size() > kSettingLabelMax)
            return false;
    return true;
}

consteval bool choices_belong_to_choice_rows() {
    for (std::size_t i = 0; i < kSettingChoices.size(); ++i) {
        const SettingWidget w = placement_of(kSettingChoices[i].id).widget;
        if (w != SettingWidget::Choice && w != SettingWidget::Toggle)
            return false;
        for (std::size_t j = i + 1; j < kSettingChoices.size(); ++j)
            if (kSettingChoices[j].id == kSettingChoices[i].id
                && kSettingChoices[j - 1].id != kSettingChoices[i].id)
                return false;
    }
    return true;
}

consteval bool widget_fits_shape() {
    using Shape = svc::ValueShape;
    for (const SettingPlacement& p : kSettingPlacements) {
        const Shape s = svc::traits_of(p.id).shape;
        bool ok = false;
        switch (p.widget) {
            case SettingWidget::NoRow:
                ok = true;
                break;
            case SettingWidget::Toggle:
            case SettingWidget::Stepper:
                ok = s == Shape::Integer;
                break;
            case SettingWidget::Choice:
                ok = s == Shape::Integer || s == Shape::Text;
                break;
            case SettingWidget::DecimalStepper:
                ok = s == Shape::Decimal;
                break;
            case SettingWidget::Pair:
            case SettingWidget::Structured:
            case SettingWidget::FilePick:
            case SettingWidget::CorePick:
            case SettingWidget::TextEntry:
                ok = s == Shape::Text;
                break;
            case SettingWidget::ListEditor:
                ok = s == Shape::List || s == Shape::Text;
                break;
            case SettingWidget::DevicePick:
                ok = s == Shape::Hex;
                break;
            case SettingWidget::SequenceCapture:
                ok = s == Shape::Integer || s == Shape::Hex || s == Shape::Text;
                break;
        }
        if (!ok)
            return false;
    }
    return true;
}

consteval bool ladders_are_sound() {
    for (const SettingPlacement& p : kSettingPlacements) {
        const svc::SettingTraits::Ladder& l = svc::traits_of(p.id).ladder;
        if (l.off && !(*l.off < l.low))
            return false;
        if (p.widget == SettingWidget::Stepper
            && (l.unit != svc::SettingTraits::Ladder::Unit::Whole || !(l.low < l.high)))
            return false;
        if (p.widget == SettingWidget::DecimalStepper
            && (l.unit != svc::SettingTraits::Ladder::Unit::Tenths || !(l.low < l.high)))
            return false;
        if (p.widget == SettingWidget::Toggle
            && (l.low != svc::SettingNumber{0} || l.high != svc::SettingNumber{1}))
            return false;
    }
    return true;
}

consteval bool choices_are_wellformed() {
    for (const SettingChoice& c : kSettingChoices) {
        if (c.label.empty() || c.label.size() > kSettingLabelMax)
            return false;
        const bool text_key = svc::traits_of(c.id).shape == svc::ValueShape::Text;
        if (text_key == c.text.empty())
            return false;
    }
    return true;
}

inline constexpr std::size_t kFewestChoices = 2;

consteval bool every_choice_key_has_values() {
    for (const SettingPlacement& p : kSettingPlacements) {
        if (p.widget != SettingWidget::Choice && p.widget != SettingWidget::Toggle)
            continue;
        std::size_t n = 0;
        for (const SettingChoice& c : kSettingChoices)
            if (c.id == p.id)
                ++n;
        if (n < kFewestChoices)
            return false;
    }
    return true;
}

static_assert(keyed_in_order(kSettingPlacements), "kSettingPlacements: row i is SettingId i");
static_assert(keyed_in_order(kSettingWords), "kSettingWords: row i is SettingId i");
static_assert(layout_is_grouped_and_parented(), "kSettingLayout: groups contiguous, parents agree");
static_assert(choices_belong_to_choice_rows(), "kSettingChoices: Choice/Toggle keys, contiguous");
static_assert(status_rows_are_drawn(), "kSettingLayout: every Status row is drawn, once each");
static_assert(
    gated_rows_are_on_generic_pages(),
    "kSettingLayout: a gated row is a Page or Status row of a generic page"
);
static_assert(
    verb_and_view_rows_on_generic_pages(),
    "kSettingLayout: a Verb or View row is a generic page's"
);
static_assert(
    verbs_and_views_are_laid_out_once(),
    "kSettingLayout: one row per verb, one View row per pane"
);

inline constexpr bool kTablesComplete = true;
static_assert(
    !kTablesComplete || no_row_and_shared_keys_point_at_rows(),
    "a NoRow key has a drawn successor; a shared key's partner owns a row"
);
static_assert(
    !kTablesComplete || every_drawn_key_has_one_layout_row(),
    "every drawn key on one page"
);
static_assert(!kTablesComplete || every_generic_group_has_rows(), "no empty settings page");
static_assert(!kTablesComplete || words_fit(), "labels and help fit the row");
static_assert(!kTablesComplete || widget_fits_shape(), "every editor fits its key's type");
static_assert(!kTablesComplete || ladders_are_sound(), "every ladder is a real range");
static_assert(!kTablesComplete || choices_are_wellformed(), "choice labels fit; text is typed");
static_assert(!kTablesComplete || every_choice_key_has_values(), "a Choice lists its values");

}
