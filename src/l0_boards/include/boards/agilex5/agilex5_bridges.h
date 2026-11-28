// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "boards/agilex5/agilex5_fabric_reach.h"
#include "boards/agilex5/agilex5_fb_scanout.h"
#include "hal/bridge_sequencer.h"
#include "hal/fabric_reachable.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/delay.h"
#include "os/fbdev_probe.h"
#include "os/raw_monotonic_clock.h"
#include "os/system_reset.h"

namespace mister::hal {
struct BoardProfile;
}

namespace mister::boards::agilex5 {

class Bridges final : public hal::IBridgeSequencer {
    TASTY_SEAT_RESIDENT(Main);

public:
    Bridges(
        const hal::BoardProfile& row,
        FabricReach& reach,
        infra::OptRef<FbScanout> scanout,
        const os::IFbdevProbe& probe,
        const os::IClock& clock,
        os::IDelay& delay,
        os::ISystemReset& reset
    ) noexcept;

    ~Bridges() override;
    Bridges(const Bridges&) = delete;
    Bridges& operator=(const Bridges&) = delete;

    [[nodiscard]] Ex<void> pre_program() override;

    [[nodiscard]] Ex<void> post_program() override;

    [[nodiscard]] Ex<void> request_board_reset() override;

    enum class Custody : std::uint8_t { Unknown, Empty, Loaded, Entered };

    [[nodiscard]] Custody custody() const noexcept;

    struct Tally {
        infra::Tally enter_refusals;
        infra::Tally reset_idle_timeouts;
        infra::Tally idled_then_failed;
    };

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

private:
    void refuse_enter_(const char* step, const Error& e) noexcept;
    void sleep_quiesce_() noexcept;

    const hal::BoardProfile& row_;
    FabricReach& reach_;
    infra::OptRef<FbScanout> scanout_;
    const os::IFbdevProbe& probe_;
    const os::IClock& clock_;
    os::IDelay& delay_;
    os::ISystemReset& reset_;

    std::optional<hal::FabricReachable> proof_;
    Custody custody_ = Custody::Unknown;
    bool idled_for_load_ = false;
    bool told_unknown_ = false;
    os::RawMonotonicClock::time_point last_access_{};
    Tally tally_{};
};

}
