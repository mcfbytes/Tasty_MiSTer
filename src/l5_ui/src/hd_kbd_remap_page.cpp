// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_kbd_remap_page.h"

#include <linux/input-event-codes.h>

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

constexpr svc::EvdevCode kClearKey{KEY_DELETE};
constexpr std::string_view kTitle = "Remap keyboard";
constexpr std::string_view kFooter = "Delete: Clear all   Back: Leave";

std::string label_of(svc::EvdevCode code) {
    return std::string{input_code_label(code).view()};
}

}

HdKbdRemapPage::HdKbdRemapPage(Spec spec) : spec_(std::move(spec)) {}

HdKbdRemapPage::~HdKbdRemapPage() {
    disarm_();
}

PageId HdKbdRemapPage::id() const {
    TASTY_SEAT_BODY(HdKbdRemapPage);
    return PageId::KbdMap;
}

void HdKbdRemapPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(HdKbdRemapPage);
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
        KbdRemapDoc::load(*entry_, app::MapSources{.files = spec_.files, .writes = spec_.writes})
    );
    arm_();
}

void HdKbdRemapPage::arm_() {
    token_ = spec_.port->arm_one(app::input::CaptureMode::OneKey);
    if (!token_) {
        refuse_();
        phase_ = Phase::Done;
    }
}

void HdKbdRemapPage::disarm_() {
    if (token_ && spec_.port)
        spec_.port->disarm();
    token_.reset();
}

void HdKbdRemapPage::take_(
    const app::input::CaptureHit& hit,
    os::RawMonotonicClock::time_point now
) {

    if (hit.key != spec_.device || hit.typed == kClearKey) {
        arm_();
        return;
    }
    if (phase_ == Phase::Source) {
        from_ = hit.code;
        phase_ = Phase::Target;
        arm_();
        return;
    }

    if (hit.code == from_) {
        doc_->clear(from_);
        last_ = label_of(from_) + " restored";
    } else if (doc_->set({.from = from_, .to = hit.code})) {
        last_ = label_of(from_) + " now sends " + label_of(hit.code);
    } else {
        refuse_();
        last_ = "That key cannot be remapped";
    }
    dirty_ = true;
    phase_ = Phase::Finishing;
    finish_at_ = now + kFinishHold;
    token_.reset();
}

bool HdKbdRemapPage::flush_() {
    if (!dirty_)
        return true;
    dirty_ = false;
    if (spec_.writes && doc_ && doc_->save(*spec_.writes))
        return true;
    refuse_();
    return false;
}

Transition HdKbdRemapPage::on_tick(PageContext& ctx) {
    TASTY_SEAT_BODY(HdKbdRemapPage);
    if (phase_ == Phase::Done)
        return Transition::pop();
    if (!ctx.clock || !spec_.port)
        return Transition{};
    const os::RawMonotonicClock::time_point now = ctx.clock->now();
    if (phase_ == Phase::Finishing) {
        if (finish_at_ && now >= *finish_at_) {
            (void)flush_();
            phase_ = Phase::Source;
            arm_();
        }
        return Transition{};
    }
    if (const std::optional<app::input::CaptureHit> hit = spec_.port->hit()) {
        if (token_ && hit->token == *token_)
            take_(*hit, now);
    }
    return Transition{};
}

Transition HdKbdRemapPage::leave_() {
    (void)flush_();
    disarm_();
    phase_ = Phase::Done;
    return Transition::pop();
}

Transition HdKbdRemapPage::clear_() {
    if (!entry_ || !spec_.writes || !KbdRemapDoc::forget(*entry_, *spec_.writes)) {
        refuse_();
        return Transition{};
    }
    doc_.emplace(KbdRemapDoc::load(*entry_, app::MapSources{}));
    dirty_ = false;
    last_ = "All keys back to their own codes";
    phase_ = Phase::Source;
    arm_();
    return Transition{};
}

Transition HdKbdRemapPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(HdKbdRemapPage);
    if (phase_ == Phase::Done)
        return Transition::pop();
    if (KeyDecoder::is_make(ev.raw, kClearKey))
        return clear_();
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Back}))
        return leave_();
    return Transition{};
}

HdPromptPage::Face HdKbdRemapPage::face() const {
    TASTY_SEAT_BODY(HdKbdRemapPage);
    Face f{};
    f.title = kTitle;
    f.footer = kFooter;
    f.canvas.kind = app::hd::CanvasModel::Kind::PadPrompt;
    (void)f.canvas.device.assign(device_);
    switch (phase_) {
        case Phase::Source:
            f.prompt = spec_.port && entry_ ? "Press the key to change" : "Not available";
            break;
        case Phase::Target:
            f.prompt = "Press the new key for " + label_of(from_);
            break;
        case Phase::Finishing:
            f.prompt = "Finishing...";
            break;
        case Phase::Done:
            break;
    }
    f.help = last_.empty() ? "Each pair is saved a second after its second key." : last_;
    return f;
}

}
