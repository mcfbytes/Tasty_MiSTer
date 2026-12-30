// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/chord_run.h"

#include "app/input/capture_frame.h"
#include "ui/controller_port.h"
#include "ui/page_call.h"
#include "ui/page_context.h"

namespace mister::ui {

using app::input::ChordHold;

bool ChordRun::arm(PageCall& at) noexcept {
    side_ = app::input::CapturedChord{};
    device_ = svc::KeyHash{};
    touched_ = svc::KeyHash{};
    since_.reset();
    token_ = at.ctx.controllers ? at.ctx.controllers->record_chord() : std::nullopt;
    return token_.has_value();
}

void ChordRun::disarm(PageCall& at) noexcept {
    if (token_ && at.ctx.controllers)
        at.ctx.controllers->disarm();
    token_.reset();
}

void ChordRun::poll(os::RawMonotonicClock::time_point now, PageCall& at) noexcept {
    if (!token_ || !at.ctx.controllers)
        return;
    const std::optional<app::input::CaptureFrame>& f = at.ctx.controllers->frame();
    if (!f || f->token != *token_ || !f->chord)
        return;
    side_ = *f->chord;
    device_ = f->device;
    touched_ = f->touched;
    if (side_.hold == ChordHold::None) {
        since_.reset();
    } else if (!since_) {
        since_ = now;
    }
}

bool ChordRun::is_only(svc::EvdevCode key) const noexcept {
    return side_.pressed().size() == 1 && side_.pressed().front() == key;
}

ChordHold ChordRun::held_long(os::RawMonotonicClock::time_point now) const noexcept {
    if (side_.closed || !since_ || now - *since_ < kHold)
        return ChordHold::None;
    return side_.hold;
}

}
