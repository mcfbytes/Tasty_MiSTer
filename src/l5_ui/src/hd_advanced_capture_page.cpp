// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_advanced_capture_page.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "app/input/capture_arm.h"
#include "app/input/capture_hit.h"
#include "app/recents/ui_write_lane.h"
#include "os/clock.h"
#include "ui/controller_port.h"
#include "ui/device_faces.h"
#include "ui/input_code_names.h"
#include "ui/key_decoder.h"
#include "ui/page_context.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "Rule keys";
constexpr std::string_view kChordFooter = "Back: Cancel";
constexpr std::string_view kKeysFooter = "Back: Save with these keys";

constexpr app::hd::StepNumber kChordStep{1};
constexpr app::hd::StepNumber kKeysStep{2};

constexpr UiButtonMask kLeaveKeys{UiEvent::Menu | UiEvent::Back};

[[nodiscard]] bool leaves_page(svc::EvdevCode typed) noexcept {
    return KeyDecoder::decode(typed.wire_key().with_release(), false).intersects(kLeaveKeys);
}

}

HdAdvancedCapturePage::HdAdvancedCapturePage(Spec spec) : spec_(std::move(spec)) {}

HdAdvancedCapturePage::~HdAdvancedCapturePage() {
    disarm_();
}

PageId HdAdvancedCapturePage::id() const {
    TASTY_SEAT_BODY(HdAdvancedCapturePage);
    return PageId::AdvancedMapCapture;
}

void HdAdvancedCapturePage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(HdAdvancedCapturePage);
    const app::input::DeviceRoster* roster = spec_.port ? spec_.port->roster() : nullptr;
    const infra::OptRef<const app::input::RosterEntry> e = roster
        ? roster->find(spec_.device)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (!e || !spec_.writes || !ctx.clock) {
        refuse_();
        phase_ = Phase::Done;
        return;
    }
    entry_ = *e;
    device_ = device_name_shown(ctx, *e);
    doc_.emplace(
        AdvancedDoc::load(
            *entry_,
            spec_.core,
            app::MapSources{.files = spec_.files, .writes = spec_.writes}
        )
    );
    arm_();
}

void HdAdvancedCapturePage::arm_() {
    token_ = spec_.port->arm_one(
        phase_ == Phase::Chord ? app::input::CaptureMode::OneHit : app::input::CaptureMode::OneKey
    );
    if (!token_) {
        refuse_();
        phase_ = Phase::Done;
    }
}

void HdAdvancedCapturePage::disarm_() {
    if (token_ && spec_.port)
        spec_.port->disarm();
    token_.reset();
}

void HdAdvancedCapturePage::take_(
    const app::input::CaptureHit& hit,
    os::RawMonotonicClock::time_point now
) {
    const bool foreign = phase_ == Phase::Chord && hit.key != spec_.device;
    const bool seen = std::ranges::find(codes_, hit.code) != codes_.end();
    const bool ending = phase_ == Phase::Keys && leaves_page(hit.typed);
    if (!foreign && !seen && !ending) {
        codes_.push_back(hit.code);
        last_code_ = now;
    }
    if (AdvancedDoc::side_full(codes_)) {
        close_phase_();
        return;
    }
    arm_();
}

void HdAdvancedCapturePage::close_phase_() {
    disarm_();
    if (phase_ == Phase::Chord) {
        chord_ = std::exchange(codes_, {});
        last_code_.reset();
        phase_ = Phase::Keys;
        arm_();
        return;
    }

    if (!doc_->record(spec_.slot, {.chord = chord_, .keys = codes_}) || !doc_->save(*spec_.writes))
        refuse_();
    phase_ = Phase::Done;
}

Transition HdAdvancedCapturePage::on_tick(PageContext& ctx) {
    TASTY_SEAT_BODY(HdAdvancedCapturePage);
    if (phase_ == Phase::Done)
        return Transition::pop();
    if (!ctx.clock || !spec_.port)
        return Transition{};
    const os::RawMonotonicClock::time_point now = ctx.clock->now();
    if (const std::optional<app::input::CaptureHit> hit = spec_.port->hit()) {
        if (token_ && hit->token == *token_)
            take_(*hit, now);
    }
    if (phase_ != Phase::Done && last_code_ && now - *last_code_ >= kIdleFinish)
        close_phase_();
    return phase_ == Phase::Done ? Transition::pop() : Transition{};
}

Transition HdAdvancedCapturePage::leave_() {
    disarm_();
    phase_ = Phase::Done;
    return Transition::pop();
}

Transition HdAdvancedCapturePage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(HdAdvancedCapturePage);
    if (phase_ == Phase::Done)
        return Transition::pop();
    if (!ev.buttons.intersects(kLeaveKeys))
        return Transition{};

    if (phase_ == Phase::Keys)
        close_phase_();
    return leave_();
}

HdPromptPage::Face HdAdvancedCapturePage::face() const {
    TASTY_SEAT_BODY(HdAdvancedCapturePage);
    Face f{};
    f.title = kTitle;
    f.canvas.kind = app::hd::CanvasModel::Kind::PadPrompt;
    (void)f.canvas.device.assign(device_);
    f.footer = phase_ == Phase::Keys ? kKeysFooter : kChordFooter;
    f.canvas.step = app::hd::StepCount{
        .at = phase_ == Phase::Chord ? kChordStep : kKeysStep,
        .of = kKeysStep
    };
    switch (phase_) {
        case Phase::Chord:
            f.prompt = entry_ ? "Press the buttons or keys that start this rule" : "Not available";
            break;
        case Phase::Keys:
            f.prompt = "Press the keys this rule sends";
            break;
        case Phase::Done:
            break;
    }
    for (const svc::EvdevCode c : codes_) {
        if (!f.help.empty())
            f.help += " + ";
        f.help += input_code_label(c).view();
    }
    return f;
}

}
