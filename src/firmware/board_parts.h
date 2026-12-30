// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>
#include <memory>

#include "infra/error.h"
#include "hal/boot_handoff.h"
#include "hal/bridge_sequencer.h"
#include "infra/opt_ref.h"
#include "hal/fpga_programmer.h"
#include "hal/board_link.h"
#include "app/proven_lw_reach.h"
#include "hal/link_lender.h"
#include "hal/pixel_clock_reach.h"
#include "hal/rate_method.h"
#include "hal/pixel_pll.h"
#include "hal/ocram_platform.h"
#include "hal/scanout_ask.h"
#include "infra/prelude.h"
#include "os_seams.h"

namespace mister::hal {
struct BoardProfile;
class BoardWindows;
}

namespace mister::infra::xthread {
struct RtStats;
}

namespace mister::hal {
class DiskLamp;
}

namespace mister::boards::agilex5 {
class FabricReach;
class FbScanout;
}

namespace mister::fw {

void release_link(hal::IBoardLink& link);

class BoardParts {
public:
    struct Refusal {
        const char* role;
        Error why;
    };

    [[nodiscard]] static std::expected<BoardParts, Refusal> make(
        const hal::BoardProfile& profile,
        hal::BoardWindows& windows,
        xthread::RtStats& stats,
        const OsSeams& seams
    );

    ~BoardParts();
    BoardParts(BoardParts&&) noexcept;

    BoardParts& operator=(BoardParts&&) = delete;
    BoardParts(const BoardParts&) = delete;
    BoardParts& operator=(const BoardParts&) = delete;

    hal::IBoardLink& link() const noexcept { return *link_; }

    [[nodiscard]] infra::OptRef<hal::DiskLamp> disk_lamp() const noexcept {
        return infra::opt_ref_of(lamp_.get());
    }

    hal::IFpgaProgrammer& programmer() const noexcept { return *programmer_; }

    [[nodiscard]] infra::OptRef<hal::IBootHandoff> boot_page() const noexcept {
        return infra::opt_ref_of(page_.get());
    }

    hal::IBridgeSequencer& bridges() const noexcept { return *bridges_; }

    const hal::IPixelPll& pixel_pll() const noexcept { return *pixel_pll_; }

    [[nodiscard]] infra::OptRef<hal::IOcramPlatform> ocram_platform() const noexcept {
        return infra::opt_ref_of(ocram_.get());
    }

    [[nodiscard]] infra::OptRef<hal::ILinkLender> link_lender() const noexcept { return lender_; }

    [[nodiscard]] infra::OptRef<app::ILwReach> lw_reach() const noexcept {
        return infra::opt_ref_of<app::ILwReach>(lw_reach_.get());
    }

    [[nodiscard]] infra::OptRef<hal::ScanoutAskCell> scanout_ask() const noexcept {
        return infra::opt_ref_of(scanout_ask_.get());
    }

    [[nodiscard]] infra::OptRef<const hal::PixelClockReachCell> pixel_clock_reach() const noexcept {
        const hal::PixelClockReachCell* cell = clock_reach_.get();
        return infra::opt_ref_of(cell);
    }

    [[nodiscard]] infra::OptRef<const hal::RateFactsCell> rate_facts() const noexcept {
        const hal::RateFactsCell* cell = rate_facts_.get();
        return infra::opt_ref_of(cell);
    }

private:
    BoardParts(
        std::unique_ptr<hal::IBoardLink> link,
        std::unique_ptr<hal::IFpgaProgrammer> programmer,
        std::unique_ptr<hal::IBootHandoff> page,
        std::unique_ptr<hal::IBridgeSequencer> bridges,
        std::unique_ptr<hal::IOcramPlatform> ocram,
        std::unique_ptr<hal::DiskLamp> lamp,
        std::unique_ptr<const hal::IPixelPll> pixel_pll
    ) noexcept;

    BoardParts(
        std::unique_ptr<hal::IBoardLink> link,
        std::unique_ptr<hal::IFpgaProgrammer> programmer,
        std::unique_ptr<boards::agilex5::FabricReach> reach,
        std::unique_ptr<boards::agilex5::FbScanout> scanout,
        std::unique_ptr<hal::ScanoutAskCell> scanout_ask,
        std::unique_ptr<hal::PixelClockReachCell> clock_reach,
        std::unique_ptr<hal::RateFactsCell> rate_facts,
        std::unique_ptr<hal::IBridgeSequencer> bridges,
        std::unique_ptr<hal::IOcramPlatform> ocram,
        hal::ILinkLender* lender,
        std::unique_ptr<app::ProvenLwReach> lw_reach,
        std::unique_ptr<const hal::IPixelPll> pixel_pll
    ) noexcept;

    std::unique_ptr<hal::IBoardLink> link_;
    std::unique_ptr<hal::IFpgaProgrammer> programmer_;
    std::unique_ptr<hal::IBootHandoff> page_;
    std::unique_ptr<boards::agilex5::FabricReach> reach_;
    std::unique_ptr<boards::agilex5::FbScanout> scanout_;
    std::unique_ptr<hal::ScanoutAskCell> scanout_ask_;
    std::unique_ptr<hal::PixelClockReachCell> clock_reach_;
    std::unique_ptr<hal::RateFactsCell> rate_facts_;
    std::unique_ptr<hal::IBridgeSequencer> bridges_;
    std::unique_ptr<hal::IOcramPlatform> ocram_;
    infra::OptRef<hal::ILinkLender> lender_;
    std::unique_ptr<app::ProvenLwReach> lw_reach_;
    std::unique_ptr<hal::DiskLamp> lamp_;
    std::unique_ptr<const hal::IPixelPll> pixel_pll_;
};

}
