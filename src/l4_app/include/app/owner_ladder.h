// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/content_owed.h"
#include "app/core_name.h"
#include "app/ladder_cell.h"
#include "app/mount_ask.h"
#include "app/owner_tally.h"
#include "app/rung_host.h"
#include "cores/boot_ladder.h"
#include "cores/core_folders.h"
#include "cores/ladder_carry.h"
#include "cores/ladder_context.h"
#include "cores/registry.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "proto/reset_edge.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class OwnerLadder final {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Ended {
        bool ok = false;
        bool touched = false;
        bool acted = false;

        bool disc_unrestarted = false;
        bool save_unread = false;
        proto::IoIndex index{};
        ContentOwed owed{};
    };

    struct Step {
        std::optional<Ended> ended{};
        bool bios_missing = false;
    };

    OwnerLadder(LadderStateCell& cell, const svc::Vfs& vfs, const os::IClock& clock) noexcept;
    OwnerLadder(const OwnerLadder&) = delete;
    OwnerLadder& operator=(const OwnerLadder&) = delete;

    [[nodiscard]] bool arm(
        const MountAsk& ask,
        const cores::CoreFactory& row,
        const cores::CoreFolders& folders,
        OwnerTally& tally
    );
    [[nodiscard]] bool arm_start(
        const CoreName& core_name,
        cores::LadderContext::CoreStartArm start,
        const cores::CoreFolders& folders,
        OwnerTally& tally
    );

    [[nodiscard]] bool arm_core(
        std::optional<proto::ResetEdge> reset,
        std::string_view config,
        const cores::CoreFactory& row,
        ContentOwed owed,
        const cores::CoreFolders& folders,
        OwnerTally& tally
    );

    [[nodiscard]] Step step(IRungHost& host);
    void drop();

    [[nodiscard]] bool live() const noexcept;
    [[nodiscard]] bool moved() const noexcept;
    [[nodiscard]] bool start_armed() const noexcept;

    [[nodiscard]] bool noreset() const noexcept;
    void clear_noreset() noexcept;
    void restore_noreset(bool carried) noexcept;

    [[nodiscard]] std::string game_name() const;

    [[nodiscard]] const LadderStateCell& cell() const noexcept { return cell_; }

private:
    [[nodiscard]] std::optional<Ended> finish_(bool ok, OwnerTally& tally);
    static void report_refusal_(const cores::BootLadder& l) noexcept;
    static void report_unread_save_() noexcept;
    void publish_(bool live);

    LadderStateCell& cell_;
    const svc::Vfs& vfs_;
    const os::IClock& clock_;
    std::unique_ptr<cores::BootLadder> ladder_;
    std::string last_dir_;

    std::string mounting_;
    std::string disc_in_;
    bool noreset_ = false;
    cores::DiscGames games_{};
    bool moved_ = false;
    bool acted_ = false;

    enum class LadderKind : std::uint8_t { None, Mount, Start, Core };
    LadderKind kind_ = LadderKind::None;

    std::array<std::string, cores::kLadderCarrySlots> slot_paths_{};
    bool drive_sounds_ = false;
    ContentOwed owed_{};
    proto::IoIndex index_{};
};

}
