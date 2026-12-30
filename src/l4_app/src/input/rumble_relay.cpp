// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/rumble_relay.h"

#include "proto/user_io/poll_shape.h"
#include "proto/user_io/rumble_motors.h"

namespace mister::app::input {

static_assert(
    proto::user_io::poll_row(proto::user_io::PollShape::RumblePoll).params == svc::kMaxPlayers,
    "the rumble row issues one parameter per player"
);

void RumbleRelay::refresh(svc::input::IRumbleOut& out) noexcept {
    TASTY_SEAT_BODY(RumbleRelay);
    const svc::input::RumblePadSet now = out.rumble_pads();
    const bool players_moved = now.players != seen_players_;
    for (const svc::PlayerIndex p : svc::kPlayers) {
        if (now.pads[p] == seen_[p].pad)
            continue;

        const hal::LinkWord held = seen_[p].word;
        seen_[p].pad = now.pads[p];
        seen_[p].word = hal::LinkWord{};
        if (held == hal::LinkWord{})
            continue;
        if (now.players.contains(p)) {
            reapplied_.add();
            apply_(p, held, out);
        } else {

            (void)out.rumble(p, proto::user_io::RumbleMotors{});
        }
    }
    if (!players_moved)
        return;
    seen_players_ = now.players;
    pads_.publish(now.players);
}

void RumbleRelay::on(const proto::LinkEvent::PolledWord& w, svc::input::IRumbleOut& out) noexcept {
    TASTY_SEAT_BODY(RumbleRelay);
    on_level(w.param.player(), w.word, out);
}

void RumbleRelay::on_level(
    svc::PlayerIndex player,
    hal::LinkWord word,
    svc::input::IRumbleOut& out
) noexcept {
    TASTY_SEAT_BODY(RumbleRelay);
    const auto held = seen_.find(player);
    if (!held) {
        out_of_range_.add();
        return;
    }
    if (word == held->word) {
        repeats_.add();
        return;
    }
    apply_(player, word, out);
}

void RumbleRelay::apply_(
    svc::PlayerIndex player,
    hal::LinkWord word,
    svc::input::IRumbleOut& out
) noexcept {
    const proto::user_io::RumbleMotors m = proto::user_io::rumble_motors(word);
    switch (out.rumble(player, m)) {
        case svc::input::RumbleApply::NoDevice:
            no_device_.add();
            return;
        case svc::input::RumbleApply::Applied:
            applied_.add();
            break;
        case svc::input::RumbleApply::Failed:

            if (failures_ == infra::Tally{})
                diag_.appendf(
                    "{\"t\":\"rumble_fail\",\"player\":%s,\"word\":%s}",
                    player.text().c_str(),
                    word.text().c_str()
                );
            failures_.add();
            break;
    }
    seen_[player].word = word;
}

}
