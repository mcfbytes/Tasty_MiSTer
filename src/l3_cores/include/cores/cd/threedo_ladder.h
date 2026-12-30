// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include "cores/boot_ladder.h"
#include "cores/core_profile.h"
#include "cores/ladder_host.h"
#include "cores/cd/row_cursor.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/clock.h"
#include "svc/vfs.h"

namespace mister::cores::cd {

class ThreeDoLadder final : public BootLadder {
    TASTY_SEAT_RESIDENT(Main);

public:
    ThreeDoLadder(const CoreProfile& profile, const LadderContext& ctx)
        : BootLadder(profile, ctx),
          row_(profile.boot_assets) {}

private:
    [[nodiscard]] LadderPc do_pc() const noexcept override {
        TASTY_SEAT_BODY(ThreeDoLadder);
        return LadderPc::of(rung_);
    }
    enum class Rung : std::uint8_t {
        Unload = 0,
        Detach = 1,
        ResetHold = 2,
        Bios = 3,
        Kanji = 4,
        MountDisc = 5,
        MountSave = 6,
        DiscInfo = 7,
        ResetRelease = 8,
        SaveLoad = 9,
        Done = LadderPc::kDone,
    };

    [[nodiscard]] Ex<bool> on_step(ILadderHost& host) override;

    RowCursor row_;
    Rung rung_ = Rung::Unload;
};

}
