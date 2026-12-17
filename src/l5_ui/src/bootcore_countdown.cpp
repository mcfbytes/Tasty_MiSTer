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
    if (state_ != State::Waiting || !ctx.bootcore)
        return false;
    if (!ctx.session.core_loaded || !ctx.session.front_end)
        return false;
    if (!reader_.take_if_changed(*ctx.bootcore, offer_))
        return false;
    if (offer_.armed && offer_.delay.immediate()) {
        load_(ctx);
        return false;
    }

    if (!offer_.armed || !ctx.clock) {
        state_ = State::Spent;
        return false;
    }
    due_ = os::Deadline::in(*ctx.clock, offer_.delay.length());
    state_ = State::Counting;
    return true;
}

void BootcoreCountdown::cancel() noexcept {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (state_ == State::Counting)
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
