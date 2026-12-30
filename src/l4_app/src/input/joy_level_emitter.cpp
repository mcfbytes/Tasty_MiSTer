// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/joy_level_emitter.h"

namespace mister::app::input {

void JoyLevelEmitter::publish(
    bool muted,
    svc::InputGates gates,
    const svc::input::InputService& svc,
    PadEgress& pads,
    const Autofire& autofire,
    InputDecodeTally& tally
) {

    svc::JoyMask seen{};
    svc::PlayerMask players{};

    const infra::Tally binds = pads.binds();
    const bool rebound = binds != binds_seen_;
    binds_seen_ = binds;
    const bool reset = reset_seen_.take(edge_reset_);
    if (reset || rebound) {
        for (PlayerLevel& level : levels_) {
            level.posted = {};

            if (reset) {
                level.zero_armed = true;
                level.offer_owed = false;
            }
        }
    }

    const infra::Tally gate_ends = pads.gate_ends();
    if (gate_ends != gate_ends_seen_) {
        for (PlayerLevel& level : levels_) {
            level.offer_owed = true;
            level.zero_armed = true;
        }
        gate_ends_seen_ = gate_ends;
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
        const svc::JoyMask held = svc.joy_mask(p);
        if (!held.empty()) {
            seen = seen.with(held);
            players = players.with(p);
        }

        const proto::PadMasks split = autofire.split(p, held);
        const svc::JoyMask mask = split.buttons;
        const svc::JoyMask rated = held.without(mask);
        level.autofire = split.autofire;

        if (mask != level.armed_mask || rated != level.armed_autofire) {
            level.armed_mask = mask;
            level.armed_autofire = rated;
            level.zero_armed = true;
        }
        if (level.rest_owed && !muted && grabbed && !osd_visible) {
            level.rest_owed = !level.posted.empty() && !pads.emit(p, proto::PadMasks{});
            if (!level.rest_owed)
                level.posted = {};
        }

        const bool changed = split.composed() != level.posted;
        if (!muted && grabbed && (changed || level.offer_owed)) {
            if (pads.emit(p, split)) {
                level.posted = split.composed();
                level.offer_owed = false;
                if (changed)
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
            if (!muted && pads.release(svc::PlayerIndex{i}, tested))
                activity_.add();

            level.zero_armed = false;
        }
    }
    tally.merge_joy(seen, players);
}

}
