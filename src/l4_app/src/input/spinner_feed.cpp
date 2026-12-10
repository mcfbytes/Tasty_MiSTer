// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/spinner_feed.h"

#include "svc/input/input_device.h"
#include "svc/input/quirk_id.h"

namespace mister::app::input {

void SpinnerFeed::on_report(
    const svc::input::InputDevice& d,
    std::optional<svc::PlayerIndex> player
) noexcept {
    if (!player || d.quirk() != svc::input::QuirkId::Mssp)
        return;
    const proto::SpinnerTravel turned = svc::input::spinner_travel(
        rules_.spinner_axis,
        d.report().motion
    );
    if (turned.none())
        return;
    PlayerSpin& s = players_[*player];
    const svc::input::SpinnerThrottle::Cut cut = svc::input::spinner_cut(
        rules_.spinner_throttle,
        svc::input::SpinnerTurn{turned, d.facts().spinner_prediv, s.rest}
    );
    s.rest = cut.rest;
    if (cut.step.none())
        return;
    s.owed = s.owed.plus(cut.step);
    s.level = s.level.turned(cut.step);
}

void SpinnerFeed::publish(bool, svc::InputGates) noexcept {
    for (const svc::PlayerIndex p : svc::kPlayers) {
        PlayerSpin& s = players_[p];
        if (s.owed.none())
            continue;
        s.owed = proto::SpinnerTravel{};
        unrouted_.add();
    }
}

}
