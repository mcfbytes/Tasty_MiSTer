// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cores/boot_ladder.h"
#include "cores/core_profile.h"
#include "cores/ladder_context.h"
#include "cores/ladder_host.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/deadline.h"
#include "proto/types.h"

namespace mister::cores::pcfx {

struct DiscPlace {
    std::string_view path{};
    std::string_view home{};
};

[[nodiscard]] std::string game_key(const DiscPlace& disc);

class PcfxLadder final : public BootLadder {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr std::chrono::milliseconds kQuietBound{5'000};

    PcfxLadder(const CoreProfile& profile, const LadderContext& ctx);

private:
    [[nodiscard]] LadderPc do_pc() const noexcept override {
        TASTY_SEAT_BODY(PcfxLadder);
        return LadderPc::of(rung_);
    }

    [[nodiscard]] LadderCarry do_carry() const noexcept override {
        TASTY_SEAT_BODY(PcfxLadder);
        return LadderCarry{.last_dir = game_};
    }
    enum class Rung : std::uint8_t {
        Quiet = 0,
        Hold = 1,
        MountDisc = 2,
        DiscIndex = 3,
        Announce = 4,
        Record = 5,
        SaveStates = 6,
        BackupIndex = 7,
        Backup = 8,
        Release = 9,
        Done = LadderPc::kDone,
    };

    [[nodiscard]] Ex<bool> on_step(ILadderHost& host) override;

    [[nodiscard]] bool steps_at_core_start() const noexcept override {
        TASTY_SEAT_BODY(PcfxLadder);
        return true;
    }

    [[nodiscard]] bool new_game_() const noexcept { return !next_game_.empty(); }

    [[nodiscard]] bool send_record_(ILadderHost& host);

    [[nodiscard]] bool ask_savestates_(ILadderHost& host);
    [[nodiscard]] bool order_backup_(ILadderHost& host);
    [[nodiscard]] Ex<bool> finished_();

    Rung rung_ = Rung::MountDisc;
    std::string game_;
    std::string next_game_;
    std::string backup_;
    bool disc_ok_ = false;
    std::optional<Error> failure_{};
    os::Deadline quiet_from_{os::Deadline::immediate()};
    os::Deadline quiet_due_{os::Deadline::immediate()};
    Half half_ = Half::Fresh;
    proto::ActKey ss_gen_{};
    os::Deadline ss_due_{os::Deadline::immediate()};
};

}
