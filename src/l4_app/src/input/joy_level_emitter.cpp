// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/joy_level_emitter.h"

namespace mister::app::input {

void JoyLevelEmitter::publish(bool muted, svc::InputGates gates) {

    svc::JoyMask seen{};
    svc::PlayerMask players{};

    const infra::Tally binds = pads_.binds();
    const bool rebound = binds != binds_seen_;
    binds_seen_ = binds;
    const bool reset = reset_seen_.take(edge_reset_);
    if (reset || rebound) {
        for (PlayerLevel& level : levels_) {
            level.posted = {};

            if (reset)
                level.zero_armed = true;
        }
    }

    if (wm_gates_.osd_visible && !gates.osd_visible) {
        for (PlayerLevel& level : levels_)
            level.rest_owed = true;
    }
    wm_gates_ = gates;
    const bool grabbed = gates.grabbed;
    const bool osd_visible = gates.osd_visible;

    for (std::uint8_t i = 0; i < svc::kMaxPlayers; ++i) {
        const svc::PlayerIndex p{i};
        PlayerLevel& level = levels_[p];
        const svc::JoyMask held = svc_.joy_mask(p);
        if (!held.empty()) {
            seen = seen.with(held);
            players = players.with(p);
        }

        const proto::PadMasks split = autofire_.split(p, held);
        const svc::JoyMask mask = split.buttons;
        const svc::JoyMask rated = held.without(mask);
        level.autofire = split.autofire;

        if (mask != level.armed_mask || rated != level.armed_autofire) {
            level.armed_mask = mask;
            level.armed_autofire = rated;
            level.zero_armed = true;
        }
        if (level.rest_owed && !muted && grabbed && !osd_visible) {
            level.rest_owed = !level.posted.empty() && !pads_.emit(p, proto::PadMasks{});
            if (!level.rest_owed)
                level.posted = {};
        }

        if (!muted && grabbed && split.composed() != level.posted) {
            if (pads_.emit(p, split)) {
                level.posted = split.composed();
                activity_.add();
            }
        }
    }

    if (!grabbed || osd_visible) {
        for (std::uint8_t i = 0; i < svc::kMaxPlayers; ++i) {
            PlayerLevel& level = levels_[svc::PlayerIndex{i}];
            if (!level.zero_armed)
                continue;
            const svc::JoyMask tested = grabbed ? level.armed_mask.with(level.autofire)
                                                : level.armed_mask;
            if (!muted && pads_.release(svc::PlayerIndex{i}, tested))
                activity_.add();

            level.zero_armed = false;
        }
    }
    tally_.merge_joy(seen, players);
}

}
