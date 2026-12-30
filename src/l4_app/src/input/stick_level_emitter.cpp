// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/stick_level_emitter.h"

namespace mister::app::input {

void StickLevelEmitter::publish(
    bool muted,
    svc::InputGates gates,
    const svc::input::InputService& svc,
    infra::OptRef<const svc::input::IStickRouting> routing,
    const proto::StatusWord& options,
    PadEgress& pads
) {

    const infra::Tally binds = pads.binds();
    const infra::Tally gate_ends = pads.gate_ends();
    if (reset_seen_.take(edge_reset_) || binds != binds_seen_)
        forget_(proto::StickPos{});
    if (gate_ends != gate_ends_seen_)
        forget_(std::nullopt);
    binds_seen_ = binds;
    gate_ends_seen_ = gate_ends;
    if (muted || !gates.grabbed || gates.osd_visible)
        return;
    const Levels placed = placed_(svc, routing, options);
    for (const svc::PlayerIndex p : svc::kPlayers) {
        PlayerSticks& sticks = levels_[p];
        for (const svc::input::StickIndex s : svc::input::kSticks) {
            const proto::StickPos pos = placed[p][s];
            if (sticks.posted[s] == pos)
                continue;
            const auto side = s.side();
            if (!side || !pads.stick(p, *side, pos))
                continue;
            sticks.posted[s] = pos;
            activity_.add();
        }
    }
}

StickLevelEmitter::Levels StickLevelEmitter::placed_(
    const svc::input::InputService& svc,
    infra::OptRef<const svc::input::IStickRouting> routing,
    const proto::StatusWord& options
) noexcept {
    Levels out{};
    for (const svc::PlayerIndex p : svc::kPlayers) {
        for (const svc::input::StickIndex s : svc::input::kSticks) {
            const proto::StickPos pos = svc::input::stick_pos(svc.stick(p, s));
            if (pos == proto::StickPos{})
                continue;
            const svc::input::StickPlace from{.player = p, .stick = s};
            const svc::input::StickPlace to = routing ? routing->route(from, options) : from;
            proto::StickPos& level = out[to.player][to.stick];
            if (level == proto::StickPos{})
                level = pos;
        }
    }
    return out;
}

void StickLevelEmitter::forget_(std::optional<proto::StickPos> at) noexcept {
    for (PlayerSticks& sticks : levels_)
        for (std::optional<proto::StickPos>& posted : sticks.posted)
            posted = at;
}

}
