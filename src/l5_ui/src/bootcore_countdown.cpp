// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/bootcore_countdown.h"

#include "app/cmd_verb.h"
#include "app/cmd_verb_sink.h"
#include "os/clock.h"
#include "ui/bootcore_page.h"
#include "ui/page_context.h"

namespace mister::ui {

std::unique_ptr<Page> BootcoreCountdown::tick(PageContext& ctx) {
    TASTY_SEAT_BODY(BootcoreCountdown);
    if (state_ == State::Counting) {
        if (ctx.clock && ctx.clock->now() >= due_)
            load_(ctx);
        return nullptr;
    }
    if (state_ != State::Waiting || !ctx.bootcore)
        return nullptr;
    if (!ctx.session.core_loaded || !ctx.session.front_end)
        return nullptr;
    if (!reader_.take_if_changed(*ctx.bootcore, offer_))
        return nullptr;
    if (offer_.armed && offer_.delay.immediate()) {
        load_(ctx);
        return nullptr;
    }

    if (!offer_.armed || !ctx.clock) {
        state_ = State::Spent;
        return nullptr;
    }
    due_ = offer_.delay.after(ctx.clock->now());
    state_ = State::Counting;
    return make_bootcore_page(*this);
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
    if (now >= due_)
        return std::chrono::seconds{};
    return std::chrono::ceil<std::chrono::seconds>(due_ - now);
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
