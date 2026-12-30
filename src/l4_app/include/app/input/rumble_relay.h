// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/input/rumble_players_cell.h"
#include "hal/types.h"
#include "infra/tally.h"
#include "infra/xthread/diag_log.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link_event.h"
#include "proto/types.h"
#include "svc/input/rumble_out.h"

namespace mister::app::input {

class RumbleRelay {
    TASTY_SEAT_RESIDENT(Input);

public:
    RumbleRelay(RumblePlayersCell& pads, xthread::DiagLog& diag) noexcept
        : pads_(pads),
          diag_(diag) {}

    RumbleRelay(const RumbleRelay&) = delete;
    RumbleRelay& operator=(const RumbleRelay&) = delete;

    void refresh(svc::input::IRumbleOut& out) noexcept;

    void on(const proto::LinkEvent::PolledWord& w, svc::input::IRumbleOut& out) noexcept;

    void on_level(
        svc::PlayerIndex player,
        hal::LinkWord word,
        svc::input::IRumbleOut& out
    ) noexcept;

    [[nodiscard]] hal::LinkWord last_applied(proto::PlayerIndex player) const noexcept {
        TASTY_SEAT_BODY(RumbleRelay);
        if (const infra::OptRef<const Seen> held = seen_.find(player))
            return held->word;
        return hal::LinkWord{};
    }

    [[nodiscard]] infra::Tally applied() const noexcept { return applied_; }

    [[nodiscard]] infra::Tally repeats() const noexcept { return repeats_; }

    [[nodiscard]] infra::Tally no_device() const noexcept { return no_device_; }

    [[nodiscard]] infra::Tally failures() const noexcept { return failures_; }

    [[nodiscard]] infra::Tally out_of_range() const noexcept { return out_of_range_; }

    [[nodiscard]] infra::Tally reapplied() const noexcept { return reapplied_; }

private:
    void apply_(svc::PlayerIndex player, hal::LinkWord word, svc::input::IRumbleOut& out) noexcept;

    RumblePlayersCell& pads_;
    xthread::DiagLog& diag_;

    struct Seen {
        svc::input::PadSignature pad{};
        hal::LinkWord word{};
    };

    infra::IndexedArray<Seen, svc::kMaxPlayers, svc::PlayerIndex> seen_{};
    svc::PlayerMask seen_players_{};
    infra::Tally applied_{};
    infra::Tally repeats_{};
    infra::Tally no_device_{};
    infra::Tally failures_{};
    infra::Tally out_of_range_{};
    infra::Tally reapplied_{};
};

}
