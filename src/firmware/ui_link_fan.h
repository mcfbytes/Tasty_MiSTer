// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/link_event_dispatch.h"
#include "app/ui_round_port.h"
#include "app/video_pump.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/link_event.h"

namespace mister::fw {

class UiLinkFan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] bool take(
        const proto::LinkEvent& ev,
        app::VideoPump& video,
        infra::OptRef<app::IUiRoundPort> round
    ) noexcept {
        TASTY_SEAT_BODY(UiLinkFan);
        return infra::dispatch<app::LinkEventRoutes<app::EventSink::Ui>>(
            ev,
            *this,
            ev,
            video,
            round
        );
    }

    [[nodiscard]] infra::Tally roundless_drops() const noexcept { return roundless_drops_; }

    using Result = bool;

    bool on(
        const proto::LinkEvent::FrameReply& r,
        const proto::LinkEvent&,
        app::VideoPump& video,
        infra::OptRef<app::IUiRoundPort>
    ) noexcept {
        video.on_frame_reply(r);
        return false;
    }

    bool on(
        const proto::LinkEvent::ButtonLevel&,
        const proto::LinkEvent& whole,
        app::VideoPump&,
        infra::OptRef<app::IUiRoundPort> round
    ) noexcept {
        return to_round_(whole, round);
    }

    bool on(
        const proto::LinkEvent::OsdMask&,
        const proto::LinkEvent& whole,
        app::VideoPump&,
        infra::OptRef<app::IUiRoundPort> round
    ) noexcept {
        return to_round_(whole, round);
    }

    bool on(
        const proto::LinkEvent::PolledWord&,
        const proto::LinkEvent& whole,
        app::VideoPump&,
        infra::OptRef<app::IUiRoundPort> round
    ) noexcept {
        return to_round_(whole, round);
    }

    bool misrouted(
        const proto::LinkEvent&,
        const proto::LinkEvent&,
        app::VideoPump&,
        infra::OptRef<app::IUiRoundPort>
    ) noexcept {
        TASTY_SEAT_BODY(UiLinkFan);
        roundless_drops_.add();
        return false;
    }

private:
    bool to_round_(const proto::LinkEvent& whole, infra::OptRef<app::IUiRoundPort> round) noexcept {
        if (round)
            return round->take_link(whole);
        roundless_drops_.add();
        return false;
    }

    infra::Tally roundless_drops_{};
};

}
