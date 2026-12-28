// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "app/output_geometry.h"
#include "hal/fb_scanout.h"
#include "hal/scanout_ask.h"
#include "hal/scanout_limits.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"

namespace mister::app {

class BlockFbScanout final : public hal::IFbScanout {
    TASTY_SEAT_RESIDENT(Ui);

public:
    BlockFbScanout(
        hal::ScanoutAskCell& asks,
        const hal::ScanoutLimits& limits,
        const IOutputGeometry& output,
        xthread::WakeRef<SeatTag::Main> main_wake
    ) noexcept;
    BlockFbScanout(const BlockFbScanout&) = delete;
    BlockFbScanout& operator=(const BlockFbScanout&) = delete;

    [[nodiscard]] Ex<void> show(const hal::FbPicture& picture) override;

    [[nodiscard]] Ex<void> show_core() override;

    [[nodiscard]] const hal::FbScanoutCaps& caps() const noexcept override {
        TASTY_SEAT_BODY(BlockFbScanout);
        return caps_;
    }

private:
    void ask_(const hal::ScanoutAsk& ask) noexcept;

    hal::ScanoutAskCell& asks_;
    const IOutputGeometry& output_;
    xthread::WakeFlag& main_wake_;
    std::array<hal::FbLayout, 1> layouts_;
    hal::FbScanoutCaps caps_;
};

}
