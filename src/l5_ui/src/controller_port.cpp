// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/controller_port.h"

#include <algorithm>
#include <utility>

namespace mister::ui {

ControllerPort::ControllerPort(Wiring wiring)
    : wiring_(std::move(wiring)),
      copy_(std::make_unique<app::input::DeviceRoster>()),
      scratch_(std::make_unique<app::input::DeviceRoster>()) {}

bool ControllerPort::pump() noexcept {
    bool moved = false;
    if (wiring_.roster && roster_reader_.take_if_changed(*wiring_.roster, *scratch_)) {
        std::swap(copy_, scratch_);
        copied_ = true;
        moved = true;
    }
    if (armed_ == app::CaptureToken::kNone || !wiring_.ends)
        return moved;
    if (const std::optional<app::input::CaptureFrame> f = frame_reader_.take_if_changed(
            wiring_.ends->frame
        )) {
        if (f->token == armed_) {
            frame_ = *f;
            moved = true;
        }
    }
    return moved;
}

std::optional<app::CaptureToken> ControllerPort::arm_(
    app::input::CaptureMode mode,
    svc::KeyHash device
) noexcept {
    if (!wiring_.ends)
        return std::nullopt;
    armed_ = wiring_.ends->arm.sample().value.token.next();
    armed_mode_ = mode;
    frame_.reset();
    wiring_.ends->arm.publish(
        app::input::CaptureArm{.token = armed_, .armed = true, .mode = mode, .device = device}
    );
    wiring_.ends->input_ctrl.kick();
    return armed_;
}

std::optional<app::CaptureToken> ControllerPort::stream(svc::KeyHash device) noexcept {
    return arm_(app::input::CaptureMode::Stream, device);
}

std::optional<app::CaptureToken> ControllerPort::stream_guns() noexcept {
    return arm_(app::input::CaptureMode::Guns, {});
}

bool ControllerPort::has_light_gun() const noexcept {
    if (roster() == nullptr)
        return false;
    return std::ranges::any_of(roster()->listed(), [](const auto& e) {
        return e->kind == app::input::DeviceKind::LightGun;
    });
}

std::optional<app::CaptureToken> ControllerPort::arm_one(app::input::CaptureMode mode) noexcept {
    if (!app::input::answers_once(mode))
        return std::nullopt;
    return arm_(mode, {});
}

std::optional<app::CaptureToken> ControllerPort::record_chord() noexcept {
    return arm_(app::input::CaptureMode::Chord, {});
}

std::optional<app::input::CaptureHit> ControllerPort::hit() noexcept {
    if (!wiring_.ends || armed_ == app::CaptureToken::kNone)
        return std::nullopt;
    if (!app::input::answers_once(armed_mode_))
        return std::nullopt;
    std::optional<app::input::CaptureHit> h = hit_reader_.take_if_changed(wiring_.ends->hit);
    if (!h || h->token != armed_)
        return std::nullopt;
    return h;
}

std::optional<svc::input::InputNotice> ControllerPort::take_notice() noexcept {
    if (!wiring_.notice)
        return std::nullopt;
    const std::optional<app::input::InputNoticeRecord> r = notice_reader_.take_if_changed(
        *wiring_.notice
    );
    if (!r)
        return std::nullopt;
    return r->notice;
}

void ControllerPort::disarm() noexcept {
    if (!wiring_.ends || armed_ == app::CaptureToken::kNone)
        return;
    wiring_.ends->arm.publish(
        app::input::CaptureArm{.token = armed_, .armed = false, .mode = armed_mode_}
    );
    armed_ = app::CaptureToken::kNone;
    frame_.reset();
    wiring_.ends->input_ctrl.kick();
}

void ControllerPort::reset_players() noexcept {
    if (!wiring_.players_reset)
        return;
    wiring_.players_reset->request();
    if (wiring_.ends)
        wiring_.ends->input_ctrl.kick();
}

}
