// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_video_proc_plan.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "proto/item_table.h"
#include "ui/audio_filter_rows.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/confirm_launch.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using VFilter = app::VideoFilterDesk::VFilter;
using MaskMode = app::VideoFilterDesk::MaskMode;

using FileStep = app::VideoFilterDesk::FileStep;

constexpr std::string_view kFromFile = "From file";
constexpr std::string_view kPresetExt = "INI";
constexpr std::string_view kTitle = "Video processing";
constexpr std::string_view kCoreSeparator = ": ";
constexpr std::string_view kResetLabel = "Reset to defaults";
constexpr std::array<std::string_view, 2> kResetBody{
    "Reset the filters, gamma and",
    "shadow mask to their defaults?",
};

constexpr FileStep file_step(bool forward) noexcept {
    return forward ? FileStep::Next : FileStep::Prev;
}

}

bool HdVideoProcPlan::DeskRow::shown() const {
    TASTY_SEAT_BODY(DeskRow);
    if (role_ == Role::Reset && !plan_.reset_ask_.shown())
        return false;
    return plan_.desk_().has_value();
}

Row HdVideoProcPlan::DeskRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(DeskRow);
    const bool verb = role_ == Role::Preset || role_ == Role::Reset;
    Row r{};
    r.kind = verb ? RowKind::Action : RowKind::Value;
    (void)r.label.assign(label_);
    (void)r.value.assign(plan_.value_(role_, slot_));
    r.enabled = !plan_.stippled_(role_, slot_);
    r.steps = steps_;
    return r;
}

Transition HdVideoProcPlan::DeskRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(DeskRow);
    return plan_.select_(role_, slot_, cx);
}

Transition HdVideoProcPlan::DeskRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(DeskRow);
    plan_.step_(role_, slot_, dir == CycleDir::Next);
    return Transition{};
}

HdVideoProcPlan::HdVideoProcPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      desk_ref_(in.ctx.filters),
      reset_ask_(
          HdAskRow::Spec{
              .label = kResetLabel,
              .body = kResetBody,
              .action = reset_action_,
              .confirm = in.ctx.launches.confirm
          }
      ) {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    (void)title_.assign(kTitle);
    if (const std::string_view core = in.items.core_name(); !core.empty()) {
        (void)title_.append(kCoreSeparator);
        (void)title_.append(core);
    }

    struct Line {
        std::string_view label;
        Role role;
        VFilter slot;
        bool steps;
    };

    constexpr std::array<Line, 13> kLines{{
        {"Load preset", Role::Preset, VFilter::Horz, false},
        {"Horz filter", Role::SlotMode, VFilter::Horz, true},
        {"Horz filter file", Role::SlotFile, VFilter::Horz, true},
        {"Vert filter", Role::SlotMode, VFilter::Vert, true},
        {"Vert filter file", Role::SlotFile, VFilter::Vert, true},
        {"Scan filter", Role::SlotMode, VFilter::Scanlines, true},
        {"Scan filter file", Role::SlotFile, VFilter::Scanlines, true},
        {"Intl filter", Role::SlotMode, VFilter::Ilace, true},
        {"Intl filter file", Role::SlotFile, VFilter::Ilace, true},
        {"Gamma correction", Role::Gamma, VFilter::Horz, true},
        {"Gamma curve", Role::GammaFile, VFilter::Horz, true},
        {"Shadow mask", Role::Mask, VFilter::Horz, true},
        {"Shadow mask file", Role::MaskFile, VFilter::Horz, true},
    }};
    deskrows_.reserve(kLines.size() + 1);
    for (const Line& l : kLines)
        deskrows_.emplace_back(*this, l.label, l.role, l.slot, l.steps);
    deskrows_.emplace_back(*this, kResetLabel, Role::Reset, VFilter::Horz, false);
    for (DeskRow& r : deskrows_)
        refs_.emplace_back(r);
}

HdVideoProcPlan::~HdVideoProcPlan() = default;

PageId HdVideoProcPlan::id() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return PageId::HdVideoProc;
}

std::string_view HdVideoProcPlan::title() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return title_.view();
}

std::span<const std::reference_wrapper<IRow>> HdVideoProcPlan::rows() const {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return refs_;
}

infra::Tally HdVideoProcPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return refusals_;
}

infra::OptRef<app::VideoFilterDesk> HdVideoProcPlan::desk_() const noexcept {
    if (!desk_ref_ || !desk_ref_->available())
        return {};
    return desk_ref_;
}

bool HdVideoProcPlan::stippled_(Role role, VFilter slot) const {
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return true;
    const bool direct = d->direct_video();
    const bool horz = d->slot_mode(VFilter::Horz).enabled();
    const bool gamma_on = d->gamma_state() == Desk::GammaState::On;
    const std::optional<MaskMode> mask = d->mask_mode();
    switch (role) {
        case Role::SlotMode:
            return slot == VFilter::Horz ? direct : (direct || !horz);
        case Role::SlotFile: {
            const bool dir = d->dir_present(Desk::FilterDir::Video);
            if (slot == VFilter::Horz)
                return !horz || !dir;
            return !d->slot_mode(slot).enabled() || !horz || !dir || direct;
        }
        case Role::Gamma:
            return d->gamma_state() == Desk::GammaState::Unsupported;
        case Role::GammaFile:
            return !gamma_on || !d->dir_present(Desk::FilterDir::Gamma);
        case Role::Mask:
            return !mask.has_value();
        case Role::MaskFile:
            return !mask.has_value()
                || *mask == MaskMode::None
                || !d->dir_present(Desk::FilterDir::ShadowMask);
        case Role::Preset:
        case Role::Reset:
            break;
    }
    return false;
}

std::string_view HdVideoProcPlan::value_(Role role, VFilter slot) const {
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return {};
    switch (role) {
        case Role::SlotMode:
            return d->slot_mode(slot).enabled() ? kFromFile : "Off";
        case Role::SlotFile:
            return filter_file_value(d->slot_file(slot));
        case Role::Gamma:
            return d->gamma_state() == Desk::GammaState::On ? "On" : "Off";
        case Role::GammaFile:
            return filter_file_value(d->gamma_curve());
        case Role::Mask:
            return Desk::mask_label(d->mask_mode().value_or(MaskMode::None));
        case Role::MaskFile:
            return filter_file_value(d->mask_file());
        case Role::Preset:
        case Role::Reset:
            break;
    }
    return {};
}

void HdVideoProcPlan::step_(Role role, VFilter slot, bool forward) {
    const infra::OptRef<Desk> d = desk_();
    if (!d || stippled_(role, slot)) {
        refusals_.add();
        return;
    }
    switch (role) {
        case Role::SlotMode:
            d->toggle_slot(slot);
            return;
        case Role::Gamma:
            d->toggle_gamma();
            return;
        case Role::SlotFile:
            d->step_slot_file(slot, file_step(forward));
            return;
        case Role::GammaFile:
            d->step_gamma_curve(file_step(forward));
            return;
        case Role::Mask:
            d->step_mask_mode(file_step(forward));
            return;
        case Role::MaskFile:
            d->step_mask_file(file_step(forward));
            return;
        case Role::Preset:
        case Role::Reset:
            return;
    }
}

Transition HdVideoProcPlan::select_(Role role, VFilter slot, const RowCx& cx) {
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return Transition{};
    switch (role) {
        case Role::Preset:
            return open_picker_(role, slot);
        case Role::Reset:
            return reset_ask_.select(cx);
        case Role::SlotFile:
        case Role::GammaFile:
        case Role::MaskFile:
            if (stippled_(role, slot)) {
                refusals_.add();
                return Transition{};
            }
            return open_picker_(role, slot);
        case Role::SlotMode:
        case Role::Gamma:
        case Role::Mask:
            step_(role, slot, true);
            return Transition{};
    }
    return Transition{};
}

Transition HdVideoProcPlan::open_picker_(Role role, VFilter slot) {
    const infra::OptRef<Desk> d = desk_();
    if (!d || !ctx_.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    BrowserSession::Request req;
    switch (role) {
        case Role::Preset:
            req.start_path = d->preset_picker_start();
            req.extensions = kPresetExt;
            break;
        case Role::SlotFile:
            req.start_path = d->picker_start(Desk::FilterDir::Video, d->slot_file(slot));
            break;
        case Role::GammaFile:
            req.start_path = d->picker_start(Desk::FilterDir::Gamma, d->gamma_curve());
            break;
        case Role::MaskFile:
            req.start_path = d->picker_start(Desk::FilterDir::ShadowMask, d->mask_file());
            break;
        case Role::SlotMode:
        case Role::Gamma:
        case Role::Mask:
        case Role::Reset:
            refusals_.add();
            return Transition{};
    }
    req.scan.include_dirs = true;
    req.policy.text_defaults = true;
    req.host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
    picking_ = role;
    picking_slot_ = slot;
    return ctx_.launches.browser->open(PageId::Browser, std::move(req));
}

Transition HdVideoProcPlan::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    const infra::OptRef<Desk> d = desk_();
    if (!d) {
        refusals_.add();
        return Transition::pop();
    }
    switch (picking_) {
        case Role::Preset:
            d->load_preset(path);
            break;
        case Role::SlotFile:
            d->set_slot_file(picking_slot_, Desk::files_of(Desk::FilterDir::Video).strip(path));
            break;
        case Role::GammaFile:
            d->set_gamma_curve(Desk::files_of(Desk::FilterDir::Gamma).strip(path));
            break;
        case Role::MaskFile:
            d->set_mask_file(Desk::files_of(Desk::FilterDir::ShadowMask).strip(path));
            break;
        case Role::SlotMode:
        case Role::Gamma:
        case Role::Mask:
        case Role::Reset:
            refusals_.add();
            break;
    }
    return Transition::pop();
}

Transition HdVideoProcPlan::ResetAction::on_yes() {
    TASTY_SEAT_BODY(ResetAction);
    const infra::OptRef<Desk> d = plan_.desk_();
    if (!d) {
        plan_.refusals_.add();
    } else {
        d->reset_to_defaults();
    }
    return Transition::pop();
}

Transition HdVideoProcPlan::on_cancel() {
    TASTY_SEAT_BODY(HdVideoProcPlan);
    return Transition::pop();
}

}
