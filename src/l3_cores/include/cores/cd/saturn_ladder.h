// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include "cores/boot_ladder.h"
#include "cores/core_profile.h"
#include "cores/ladder_carry.h"
#include "cores/ladder_context.h"
#include "cores/ladder_host.h"
#include "cores/cd/row_cursor.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/clock.h"
#include "proto/ram_cart.h"
#include "svc/vfs.h"

namespace mister::cores::cd {

class SaturnLadder final : public BootLadder {
    TASTY_SEAT_RESIDENT(Main);

public:
    SaturnLadder(const CoreProfile& profile, const LadderContext& ctx)
        : BootLadder(profile, ctx),
          row_(profile.boot_assets),
          games_(ctx.games),
          reset_arm_(ctx.kind() == LadderContext::ArmKind::Reset),
          rung_(reset_arm_ ? Rung::ResetHold : Rung::Unload) {}

    [[nodiscard]] bool staged() const noexcept { return stage_; }

private:
    [[nodiscard]] LadderPc do_pc() const noexcept override {
        TASTY_SEAT_BODY(SaturnLadder);
        return LadderPc::of(rung_);
    }

    [[nodiscard]] LadderCarry do_carry() const noexcept override {
        TASTY_SEAT_BODY(SaturnLadder);
        return LadderCarry{.last_dir = image_dir(), .games = games_};
    }

    enum class Rung : std::uint8_t {
        Unload = 0,
        Detach = 1,
        ResetHold = 2,
        Bios = 3,
        MountDisc = 4,
        MountSave = 5,
        BootHeader = 6,
        ResetRelease = 7,
        SaveLoad = 8,
        Done = LadderPc::kDone,
    };

    [[nodiscard]] Ex<bool> on_step(ILadderHost& host) override;

    void enter_header_();

    RowCursor row_;
    DiscGames games_;
    bool reset_arm_;
    Rung rung_;
    bool stage_ = false;
    proto::RamCart cart_ = proto::RamCart::None;
};

}
