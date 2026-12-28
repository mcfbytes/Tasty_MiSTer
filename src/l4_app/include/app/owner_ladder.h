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
#include "app/link_tx_channel.h"
#include "app/mount_ask.h"
#include "app/owner_tally.h"
#include "cores/boot_ladder.h"
#include "cores/core_folders.h"
#include "cores/ladder_carry.h"
#include "cores/ladder_context.h"
#include "cores/ladder_host.h"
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
        proto::IoIndex index{};
        ContentOwed owed{};
    };

    struct Step {
        std::optional<Ended> ended{};
        bool bios_missing = false;
    };

    OwnerLadder(
        const LinkTxChannel<SeatTag::Main>& inbox,
        LadderStateCell& cell,
        OwnerTally& tally,
        const svc::Vfs& vfs,
        const os::IClock& clock
    ) noexcept;
    OwnerLadder(const OwnerLadder&) = delete;
    OwnerLadder& operator=(const OwnerLadder&) = delete;

    [[nodiscard]] bool arm(
        const MountAsk& ask,
        const cores::CoreFactory& row,
        cores::ILadderHost& host,
        const cores::CoreFolders& folders
    );
    [[nodiscard]] bool arm_start(
        const CoreName& core_name,
        cores::LadderContext::CoreStartArm start,
        cores::ILadderHost& host,
        const cores::CoreFolders& folders
    );

    [[nodiscard]] bool arm_core(
        std::optional<proto::ResetEdge> reset,
        std::string_view config,
        const cores::CoreFactory& row,
        cores::ILadderHost& host,
        ContentOwed owed,
        const cores::CoreFolders& folders
    );

    [[nodiscard]] Step step();
    void drop();

    [[nodiscard]] bool live() const noexcept;
    [[nodiscard]] bool moved() const noexcept;
    [[nodiscard]] bool start_armed() const noexcept;

    [[nodiscard]] bool noreset() const noexcept;
    void clear_noreset() noexcept;
    void restore_noreset(bool carried) noexcept;

    [[nodiscard]] const LadderStateCell& cell() const noexcept { return cell_; }

private:
    [[nodiscard]] std::optional<Ended> finish_(bool ok);
    void report_refusal_() const noexcept;
    void report_unread_save_() const noexcept;
    void publish_(bool live);

    const LinkTxChannel<SeatTag::Main>& inbox_;
    LadderStateCell& cell_;
    OwnerTally& tally_;
    const svc::Vfs& vfs_;
    const os::IClock& clock_;
    std::unique_ptr<cores::BootLadder> ladder_;
    std::string last_dir_;
    bool noreset_ = false;
    cores::DiscGames games_{};
    bool moved_ = false;

    enum class LadderKind : std::uint8_t { None, Mount, Start, Core };
    LadderKind kind_ = LadderKind::None;

    std::array<std::string, cores::kLadderCarrySlots> slot_paths_{};
    bool drive_sounds_ = false;
    ContentOwed owed_{};
    proto::IoIndex index_{};
};

}
