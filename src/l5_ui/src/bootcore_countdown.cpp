// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/bootcore_countdown.h"

#include <string_view>

#include "app/cmd_verb.h"
#include "app/cmd_verb_sink.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "ui/page_context.h"

namespace mister::ui {

bool BootcoreCountdown::tick(PageContext& ctx) {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (state_ == State::Counting) {
        if (ctx.clock && due_.expired(*ctx.clock))
            load_(ctx);
        return false;
    }
    if (state_ != State::Waiting)
        return false;
    if (!ctx.session.front_end)
        return false;
    if (!reader_.take_if_changed(ctx.bootcore, offer_))
        return false;
    if (offer_.armed && offer_.delay.immediate()) {
        load_(ctx);
        return false;
    }

    if (!offer_.armed || !ctx.clock || key_first_) {
        state_ = State::Spent;
        return false;
    }
    due_ = os::Deadline::in(*ctx.clock, offer_.delay.length());
    state_ = State::Counting;
    return true;
}

bool BootcoreCountdown::on_key(proto::KeyCode edge) noexcept {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (state_ == State::Waiting)
        key_first_ = true;
    if (state_ != State::Counting)
        return false;
    state_ = State::Spent;
    ending_key_ = svc::EvdevCode::of(edge);
    return true;
}

bool BootcoreCountdown::claims(proto::KeyCode edge) noexcept {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (ending_key_ != svc::EvdevCode::of(edge))
        return false;
    if (edge.is_release())
        ending_key_.reset();
    return true;
}

void BootcoreCountdown::cancel() noexcept {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (state_ != State::Loading)
        state_ = State::Spent;
}

void BootcoreCountdown::on_core_loaded(bool front_end) noexcept {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (state_ != State::Waiting || !front_end)
        state_ = State::Spent;
}

std::optional<std::chrono::seconds> BootcoreCountdown::remaining(
    os::RawMonotonicClock::time_point now
) const noexcept {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (!armed())
        return std::nullopt;
    if (due_.expired_at(now))
        return std::chrono::seconds{};
    return std::chrono::ceil<std::chrono::seconds>(due_.remaining(now));
}

void BootcoreCountdown::load_(PageContext& ctx) {
    const std::string_view path = offer_.path.view();
    bool taken = false;
    if (ctx.route) {
        switch (offer_.load) {
            case app::XmlKind::Mgl:
                taken = ctx.route->on(app::CmdVerb::Playlist{path});
                break;
            case app::XmlKind::Mra:
                taken = ctx.route->on(app::CmdVerb::LoadCore{path, app::CmdVerb::RbfOrMra::Mra});
                break;
            case app::XmlKind::Rbf:
                taken = ctx.route->on(app::CmdVerb::LoadCore{path, app::CmdVerb::RbfOrMra::Rbf});
                break;
        }
    }
    if (taken) {
        state_ = State::Loading;
        return;
    }
    refusals_.add();
    state_ = State::Spent;
}

}
