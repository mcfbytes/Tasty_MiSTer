// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_core_about_plan.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>

#include "app/slot_occupancy.h"
#include "proto/conf_str.h"
#include "proto/item_table.h"
#include "ui/core_port.h"
#include "ui/hd_list_page.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

struct AboutKind {
    proto::ItemKind kind;
    std::string_view label;
};

constexpr std::array<AboutKind, 3> kAboutKinds{{
    {proto::ItemKind::Version, "Version"},
    {proto::ItemKind::Info, {}},
    {proto::ItemKind::CfgVer, "Config version"},
}};

const AboutKind* about_kind(proto::ItemKind k) noexcept {
    for (const AboutKind& a : kAboutKinds) {
        if (a.kind == k)
            return &a;
    }
    return nullptr;
}

constexpr std::string_view kCoreNameLabel = "Core name";

struct SourceLabel {
    app::SlotSource source;
    std::string_view file;
    std::string_view image;
};

constexpr std::array<SourceLabel, 4> kSourceLabels{{
    {app::SlotSource::User, "Loaded file", "Mounted image"},
    {app::SlotSource::Remembered, "Remembered file", "Remembered image"},
    {app::SlotSource::Script, "Script file", "Script image"},
    {app::SlotSource::Start, "Start file", "Start image"},
}};

const SourceLabel* source_label(app::SlotSource s) noexcept {
    for (const SourceLabel& l : kSourceLabels) {
        if (l.source == s)
            return &l;
    }
    return nullptr;
}

}

HdCoreAboutPlan::HdCoreAboutPlan(const HdPlanInputs& in) {
    TASTY_SEAT_BODY(HdCoreAboutPlan);
    for (const proto::Item& it : in.items.items()) {
        const AboutKind* a = about_kind(it.kind);
        if (a == nullptr || proto::evaluate(it, in.env.hdmask).hidden)
            continue;
        if (!a->label.empty()) {
            Line& l = lines_.emplace_back(Line{std::string(a->label), {}});
            (void)l.value.assign(in.items.subfield(it, 1));
            continue;
        }
        for (unsigned n = 1; n < it.subfield_count; ++n) {
            const std::string_view text = in.items.subfield(it, n);
            if (!text.empty())
                lines_.push_back(Line{std::string(text), {}});
        }
    }

    if (!lines_.empty()) {
        Line& name = *lines_.emplace(lines_.begin(), Line{std::string(kCoreNameLabel), {}});
        (void)name.value.assign(in.items.core_name());
        add_files_(in);
    }
    HdListPage::kMaxRows.clip(lines_);

    rows_.reserve(lines_.size());
    for (const Line& l : lines_) {
        refs_.emplace_back(
            rows_.emplace_back(HdValueRow::Spec{.label = l.label, .value = l.value})
        );
    }
}

void HdCoreAboutPlan::add_files_(const HdPlanInputs& in) {
    if (!in.ctx.core)
        return;
    const app::SlotOccupancy* held = in.ctx.core->occupancy();
    if (held == nullptr || held->conf_gen != in.env.conf_gen)
        return;
    for (const std::optional<app::SlotHolding>& place : held->slots) {
        if (!place)
            break;
        const app::SlotHolding& slot = *place;
        const SourceLabel* l = source_label(slot.source);
        if (l == nullptr || slot.name.view().empty())
            continue;
        const bool image = slot.row.kind == proto::FileRowKind::Mount;
        Line& line = lines_.emplace_back(Line{std::string(image ? l->image : l->file), {}});
        (void)line.value.assign(slot.name.view());
    }
}

PageId HdCoreAboutPlan::id() const {
    TASTY_SEAT_BODY(HdCoreAboutPlan);
    return PageId::HdCoreAbout;
}

std::string_view HdCoreAboutPlan::title() const {
    TASTY_SEAT_BODY(HdCoreAboutPlan);
    return "About this core";
}

std::span<const std::reference_wrapper<IRow>> HdCoreAboutPlan::rows() const {
    TASTY_SEAT_BODY(HdCoreAboutPlan);
    return refs_;
}

}
