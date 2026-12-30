// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>

#include "boards/agilex5/agilex5_entered_marker.h"
#include "boards/agilex5/agilex5_fabric_reach.h"
#include "boards/agilex5/agilex5_fb_scanout.h"
#include "boards/agilex5/agilex5_pclk_page.h"
#include "boards/agilex5/agilex5_programmer.h"
#include "boards/agilex5/agilex5_shell.h"
#include "hal/bridge_sequencer.h"
#include "hal/entry_verdict.h"
#include "hal/fabric_reachable.h"
#include "hal/link_lender.h"
#include "hal/load_refusal.h"
#include "hal/load_refusal_sink.h"
#include "hal/lw_view_hold.h"
#include "hal/lw_view_lender.h"
#include "hal/pixel_clock_reach.h"
#include "hal/posted_pair.h"
#include "hal/proven_lw.h"
#include "hal/rate_method.h"
#include "hal/reach_lend.h"
#include "hal/scanout_ask.h"
#include "infra/error.h"
#include "infra/inplace_vector.h"
#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "infra/unique_fd.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "os/delay.h"
#include "os/fbdev_probe.h"
#include "os/raw_monotonic_clock.h"
#include "os/system_reset.h"

namespace mister::hal {
struct BoardProfile;
}

namespace mister::boards::agilex5 {

class Bridges final : public hal::IBridgeSequencer,
                      public hal::ILinkLender,
                      public hal::ILwViewLender {
    TASTY_SEAT_RESIDENT(Main);

public:
    Bridges(
        const hal::BoardProfile& row,
        Programmer& programmer,
        FabricReach& reach,
        infra::OptRef<FbScanout> scanout,
        infra::OptRef<const hal::ScanoutAskCell> asks,
        infra::OptRef<hal::PixelClockReachCell> clock_reach,
        infra::OptRef<hal::RateFactsCell> rate_facts,
        const os::IFbdevProbe& probe,
        const os::IClock& clock,
        os::IDelay& delay,
        os::ISystemReset& reset,
        hal::ILoadRefusalSink& refusals
    ) noexcept;

    ~Bridges() override;
    Bridges(const Bridges&) = delete;
    Bridges& operator=(const Bridges&) = delete;

    [[nodiscard]] Ex<void> pre_program() override;

    [[nodiscard]] Ex<void> post_program(const hal::EntryVerdict& verdict) override;

    [[nodiscard]] bool adopt_boot_core() override;

    [[nodiscard]] Ex<void> request_board_reset() override;

    void leave_for_handoff() noexcept override;

    void serve_scanout() noexcept override;
    [[nodiscard]] bool scanout_unread() const noexcept override;

    void blank_scanout() noexcept override;

    void restore_scanout(hal::AfterBlack after) noexcept override;

    void serve_rate(hal::RateMethod method) noexcept override;
    [[nodiscard]] std::optional<os::Deadline> rate_due() const noexcept override;
    [[nodiscard]] bool rate_offered() const noexcept override;

    static constexpr std::chrono::milliseconds kRateReadPeriod{1000};

    [[nodiscard]] Ex<hal::ReachLend> lend() override;

    void withdraw() noexcept override;

    [[nodiscard]] Ex<hal::LwViewHold> hold() override;

    enum class Custody : std::uint8_t { Unknown, Empty, Loaded, Entered };

    [[nodiscard]] Custody custody() const noexcept;

    [[nodiscard]] Ex<bool> inherited_entry_on_record() const;

private:
    friend struct BridgesTestAccess;

    struct EnteredCore {
        hal::CoreName core;
        hal::RbfDigest rbf;
        hal::LwMapGeneration map;
    };

    struct Wanted {
        hal::ScanoutAsk ask;
        std::optional<hal::CoreName> under;
    };
    enum class OnStuck : std::uint8_t { Refuse, Proceed };

    enum class Run : std::uint8_t { Low, Raised, Stuck };

    enum class FabricMemory : std::uint8_t { Absent, Calibrating, Ready, Failed, TimedOut };

    enum class AfterLeave : std::uint8_t { Unmap, KeepLend };
    [[nodiscard]] Ex<hal::ProvenLw> map_shell_(
        const hal::FabricReachable& proof,
        hal::ProvenLw::Span span
    ) const;

    [[nodiscard]] Ex<hal::ProvenLw> map_page_(
        const hal::FabricReachable& proof,
        hal::LwOffset at,
        hal::LwExtent len,
        hal::ProvenLw::Span span
    ) const;
    void enter_rate_() noexcept;
    void drop_rate_() noexcept;
    void tell_rate_(const hal::RateFacts& facts) noexcept;
    void enter_(const hal::EntryVerdict::Enter& e);

    [[nodiscard]] bool advance_memory_() noexcept;
    void tell_clock_reach_(hal::PixelClockReach reach) noexcept;
    [[nodiscard]] hal::PixelClockReach entered_clock_reach_() const noexcept;
    void enter_scanout_(const hal::CoreName& core) noexcept;
    void settle_scanout_() noexcept;
    void apply_scanout_() noexcept;
    void say_show_(ShowTaken taken) noexcept;
    [[nodiscard]] Ex<void> idle_scanout_(OnStuck on_stuck) noexcept;
    [[nodiscard]] Ex<void> idle_inherited_block_(const hal::FabricReachable& proof) noexcept;
    [[nodiscard]] bool still_ours_() const noexcept;
    [[noreturn]] void end_on_foreign_fabric_() noexcept;
    [[nodiscard]] Ex<void> leave_(
        const char* going_on,
        OnStuck on_stuck,
        AfterLeave after
    ) noexcept;
    void forget_entry_() noexcept;
    void unmap_all_() noexcept;
    [[nodiscard]] Ex<void> stop_inherited_() noexcept;
    [[nodiscard]] Ex<void> run_stop_(
        std::span<const MarkerScan::Found> markers,
        const char* guard
    ) noexcept;
    void remove_all_(std::span<const MarkerScan::Found> markers) noexcept;
    [[nodiscard]] Error refuse_memory_() noexcept;
    void refuse_enter_(const char* step, const Error& e) noexcept;
    void refuse_scanout_(const char* step, const Error& e) noexcept;
    void sleep_quiesce_() noexcept;

    const hal::BoardProfile& row_;
    Programmer& programmer_;
    FabricReach& reach_;
    infra::OptRef<FbScanout> scanout_;
    infra::OptRef<const hal::ScanoutAskCell> asks_;
    infra::OptRef<hal::PixelClockReachCell> clock_reach_;
    infra::OptRef<hal::RateFactsCell> rate_cell_;
    const os::IFbdevProbe& probe_;
    const os::IClock& clock_;
    os::IDelay& delay_;
    os::ISystemReset& reset_;
    hal::ILoadRefusalSink& refusals_;
    std::span<const ShellMap> maps_ = kShellMaps;

    std::optional<hal::FabricReachable> proof_;
    std::optional<hal::ProvenLw> shell_lw_;
    std::optional<ShellPort> shell_;
    std::optional<PclkPage> pclk_;
    os::Deadline rate_read_ = os::Deadline::immediate();
    hal::RateFacts told_rate_{};
    std::optional<EnteredCore> entered_;
    Run run_ = Run::Low;
    FabricMemory memory_ = FabricMemory::Absent;
    os::Deadline calibration_ = os::Deadline::immediate();
    bool marked_ = false;
    bool adopted_ = false;
    bool adopt_pending_ = false;

    infra::InplaceVector<infra::PathText, MarkerScan::kMax> deferred_{};
    std::optional<infra::UniqueFd> lw_node_{};
    Custody custody_ = Custody::Unknown;
    bool lending_ = false;
    hal::LwViewCount views_{};
    bool told_unknown_ = false;
    bool told_no_block_ = false;
    std::optional<ShowTaken> said_show_{};
    bool blanked_ = false;
    os::RawMonotonicClock::time_point last_access_{};
    hal::ScanoutAskCell::Reader ask_reader_{};
    std::optional<Wanted> wanted_{};
    std::optional<hal::CoreName> last_core_{};
};

}
