// SPDX-License-Identifier: GPL-3.0-or-later
#include "board_parts.h"

#include "hal/disk_lamp.h"

#include <array>
#include <cstdlib>
#include <cstdio>
#include <string_view>
#include <utility>

#include "infra/seat.h"
#include "hal/board_profile.h"
#include "hal/board_windows.h"
#include "hal/fact_field.h"
#include "hal/gpo_gpi_port.h"
#include "hal/link_timing.h"
#include "boards/agilex5/agilex5_bridges.h"
#include "boards/agilex5/agilex5_fabric_reach.h"
#include "boards/agilex5/agilex5_fb_scanout.h"
#include "boards/agilex5/agilex5_gated_pair_link.h"
#include "boards/agilex5/agilex5_integer_pll.h"
#include "boards/agilex5/agilex5_ocram_platform.h"
#include "boards/agilex5/agilex5_programmer.h"
#include "boards/cyclone_v/cyclone_v_bridges.h"
#include "boards/cyclone_v/cyclone_v_ocram_platform.h"
#include "boards/cyclone_v/cyclone_v_programmer.h"
#include "boards/cyclone_v/cyclone_v_uboot_handoff_page.h"
#include "boards/refusing_bridges.h"
#include "boards/refusing_board_link.h"
#include "infra/prelude.h"
#include "boards/refusing_pixel_pll.h"
#include "boards/refusing_programmer.h"
#include "svc/video/fractional_pll.h"

namespace mister::fw {

void release_link(hal::IBoardLink& link) {
    const mister::SeatScope stands_in_for_rt{mister::SeatTag::RT};
    link.deselect();
    link.set_core_reset(false);
}

namespace {

std::unexpected<BoardParts::Refusal> refuse_after_link(
    hal::IBoardLink& link,
    const char* role,
    const Error& why
) {
    release_link(link);
    return std::unexpected(BoardParts::Refusal{role, why});
}

void say_unresolved_timing(const Error& e) {
    using enum hal::FactField;
    constexpr std::array kTimingFields{
        TimingWordNs,
        TimingBeatNs,
        TimingBaseRoundNs,
        TimingSleepNs,
        TimingRoundBudgetWords,
        TimingLoadBudgetWords,
        TimingAckSoftSpins,
        TimingAckTimeoutNs
    };
    for (const hal::FactField f : kTimingFields) {
        if (hal::fact_ordinal(f) != e.detail)
            continue;
        const std::string_view field = hal::fact_field_name(f);
        std::fprintf(
            stderr,
            "mister: the link stays dark: %.*s is Unmeasured on this row\n",
            static_cast<int>(field.size()),
            field.data()
        );
        return;
    }
}

std::unique_ptr<const hal::IPixelPll> required(std::unique_ptr<const hal::IPixelPll> pll) noexcept {
    if (!pll) {
        std::fprintf(stderr, "mister: this board row was built without a pixel PLL\n");
        std::abort();
    }
    return pll;
}

}

BoardParts::~BoardParts() = default;
BoardParts::BoardParts(BoardParts&&) noexcept = default;

BoardParts::BoardParts(
    std::unique_ptr<hal::IBoardLink> link,
    std::unique_ptr<hal::IFpgaProgrammer> programmer,
    std::unique_ptr<hal::IBootHandoff> page,
    std::unique_ptr<hal::IBridgeSequencer> bridges,
    std::unique_ptr<hal::IOcramPlatform> ocram,
    std::unique_ptr<hal::DiskLamp> lamp,
    std::unique_ptr<const hal::IPixelPll> pixel_pll
) noexcept
    : link_(std::move(link)),
      programmer_(std::move(programmer)),
      page_(std::move(page)),
      bridges_(std::move(bridges)),
      ocram_(std::move(ocram)),
      lamp_(std::move(lamp)),
      pixel_pll_(required(std::move(pixel_pll))) {}

BoardParts::BoardParts(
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
) noexcept
    : link_(std::move(link)),
      programmer_(std::move(programmer)),
      reach_(std::move(reach)),
      scanout_(std::move(scanout)),
      scanout_ask_(std::move(scanout_ask)),
      clock_reach_(std::move(clock_reach)),
      rate_facts_(std::move(rate_facts)),
      bridges_(std::move(bridges)),
      ocram_(std::move(ocram)),
      lender_(infra::opt_ref_of(lender)),
      lw_reach_(std::move(lw_reach)),
      pixel_pll_(required(std::move(pixel_pll))) {}

std::expected<BoardParts, BoardParts::Refusal> BoardParts::make(
    const hal::BoardProfile& profile,
    hal::BoardWindows& windows,
    xthread::RtStats& stats,
    const OsSeams& seams
) {
    switch (profile.id) {
        case hal::BoardId::De10Nano: {
            auto mailbox = windows.take_gpo_gpi();
            if (!mailbox)
                return std::unexpected(Refusal{"GpoGpiPort::open", mailbox.error()});

            auto bus = hal::GpoGpiPort::open(
                std::move(*mailbox),
                hal::LookPolicy::TakeOver,
                &stats
            );
            if (!bus)
                return std::unexpected(Refusal{"GpoGpiPort::open", bus.error()});
            if (bus->look == hal::LinkLook::LwHostEnabled) {
                std::fprintf(
                    stderr,
                    "mister: the LW host enable was held at startup: taking it over, "
                    "the identification clears it\n"
                );
            }
            auto link = std::make_unique<hal::GpoGpiPort>(std::move(bus->bus));
            auto prog = boards::cyclone_v::Programmer::open(windows);
            if (!prog)
                return refuse_after_link(
                    *link,
                    "BoardParts::make (cyclone_v::Programmer::open)",
                    prog.error()
                );
            auto page = boards::cyclone_v::UbootHandoffPage::open();
            if (!page)
                return refuse_after_link(
                    *link,
                    "BoardParts::make (cyclone_v::UbootHandoffPage::open)",
                    page.error()
                );
            auto brg = boards::cyclone_v::Bridges::open(windows, seams.delay);
            if (!brg)
                return refuse_after_link(
                    *link,
                    "BoardParts::make (cyclone_v::Bridges::open)",
                    brg.error()
                );

            auto ocram = boards::cyclone_v::OcramPlatform::open(
                boards::cyclone_v::BridgeLends{brg->rstmgr_lend(), brg->sysmgr_lend()}
            );
            if (!ocram)
                return refuse_after_link(
                    *link,
                    "BoardParts::make (cyclone_v::OcramPlatform::open)",
                    ocram.error()
                );

            auto lamp = std::make_unique<hal::DiskLamp>(*link);
            return BoardParts(
                std::move(link),
                std::make_unique<boards::cyclone_v::Programmer>(std::move(*prog)),
                std::make_unique<boards::cyclone_v::UbootHandoffPage>(std::move(*page)),
                std::make_unique<boards::cyclone_v::Bridges>(std::move(*brg)),
                std::make_unique<boards::cyclone_v::OcramPlatform>(std::move(*ocram)),
                std::move(lamp),
                std::make_unique<svc::video::FractionalPll>()
            );
        }
        case hal::BoardId::De25Nano: {
            const auto loader = profile.program.loader();
            if (!loader) {
                return std::unexpected(
                    Refusal{
                        "BoardParts::make (agilex5::Programmer)",
                        Error{Errc::unimplemented, ERR_SITE(), 0}
                    }
                );
            }

            auto prog = std::make_unique<boards::agilex5::Programmer>(*loader, seams.clock);
            if (const auto missing = prog->probe())
                prog->report_missing(*missing);
            auto reach = std::make_unique<boards::agilex5::FabricReach>(
                *prog,
                *loader,
                seams.clock,
                seams.delay
            );
            auto scanout = std::make_unique<boards::agilex5::FbScanout>(seams.delay);

            auto ask = std::make_unique<hal::ScanoutAskCell>();

            auto clock_reach = std::make_unique<hal::PixelClockReachCell>();
            auto rate_facts = std::make_unique<hal::RateFactsCell>();
            auto brg = std::make_unique<boards::agilex5::Bridges>(
                profile,
                *prog,
                *reach,
                infra::OptRef<boards::agilex5::FbScanout>{*scanout},
                infra::OptRef<const hal::ScanoutAskCell>{*ask},
                infra::OptRef<hal::PixelClockReachCell>{*clock_reach},
                infra::OptRef<hal::RateFactsCell>{*rate_facts},
                seams.fbdev,
                seams.clock,
                seams.delay,
                seams.reset,
                seams.refusals
            );

            auto lw_reach = std::make_unique<app::ProvenLwReach>(*brg);

            const auto timing = hal::LinkTimingValues::resolve(profile.timing, ERR_SITE());
            if (!timing)
                say_unresolved_timing(timing.error());
            auto gated = timing ? boards::agilex5::GatedPairLink::over(profile, *timing, &stats)
                                : std::nullopt;
            if (!gated) {
                return BoardParts(
                    std::make_unique<boards::RefusingBoardLink>(),
                    std::move(prog),
                    std::move(reach),
                    std::move(scanout),
                    std::move(ask),
                    std::move(clock_reach),
                    std::move(rate_facts),
                    std::move(brg),
                    nullptr,
                    nullptr,
                    std::move(lw_reach),
                    std::make_unique<boards::agilex5::IntegerPll>()
                );
            }
            auto link = std::make_unique<boards::agilex5::GatedPairLink>(std::move(*gated));
            hal::ILinkLender* const lender = brg.get();

            auto ocram = std::make_unique<boards::agilex5::OcramPlatform>(*brg);
            return BoardParts(
                std::move(link),
                std::move(prog),
                std::move(reach),
                std::move(scanout),
                std::move(ask),
                std::move(clock_reach),
                std::move(rate_facts),
                std::move(brg),
                std::move(ocram),
                lender,
                std::move(lw_reach),
                std::make_unique<boards::agilex5::IntegerPll>()
            );
        }
        case hal::BoardId::Zynq7000:
            return BoardParts(
                std::make_unique<boards::RefusingBoardLink>(),
                std::make_unique<boards::RefusingProgrammer>(),
                nullptr,
                std::make_unique<boards::RefusingBridges>(),
                nullptr,
                nullptr,
                std::make_unique<boards::RefusingPixelPll>()
            );
        case hal::BoardId::SpiSbc:
            return BoardParts(
                std::make_unique<boards::RefusingBoardLink>(),
                std::make_unique<boards::RefusingProgrammer>(),
                nullptr,
                std::make_unique<boards::RefusingBridges>(),
                nullptr,
                nullptr,
                std::make_unique<boards::RefusingPixelPll>()
            );
    }

    return std::unexpected(Refusal{"BoardParts::make", Error{Errc::dt_missing, ERR_SITE(), 0}});
}

}
