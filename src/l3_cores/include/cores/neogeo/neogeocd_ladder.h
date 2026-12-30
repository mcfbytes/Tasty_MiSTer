// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "cores/boot_ladder.h"
#include "cores/core_profile.h"
#include "cores/ladder_context.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"

namespace mister::cores::neogeo {

class NeoGeoCdLadder final : public BootLadder {
    TASTY_SEAT_RESIDENT(Main);

public:
    NeoGeoCdLadder(const CoreProfile& profile, const LadderContext& ctx);

private:
    [[nodiscard]] LadderPc do_pc() const noexcept override {
        TASTY_SEAT_BODY(NeoGeoCdLadder);
        return LadderPc::of(rung_);
    }
    enum class Rung : std::uint8_t {
        Unload = 0,
        Walk = 1,
        MountDisc = 2,
        Reset = 3,
        Release = 4,
        Done = LadderPc::kDone,
    };

    [[nodiscard]] Ex<bool> on_step(ILadderHost& host) override;
    [[nodiscard]] bool walk_answered_(ILadderHost& host);

    Rung rung_ = Rung::Unload;
    proto::ActKey walk_gen_{};
    bool walk_ordered_ = false;
    std::optional<os::RawMonotonicClock::time_point> refused_since_{};
};

}
