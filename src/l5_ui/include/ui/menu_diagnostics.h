// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/load_estimate.h"
#include "cores/progress.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"

namespace mister::ui {

class CoreCellMirror;
class PageDeadlines;
class PageStack;
class SdramLatch;
class ShowEdgeLatch;

class MenuDiagnostics final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        const PageStack& stack;
        const PageDeadlines& deadlines;
        const CoreCellMirror& mirror;
        const ShowEdgeLatch& show_latch;
        const SdramLatch& sdram_latch;
    };

    explicit MenuDiagnostics(Wiring w) noexcept : w_(w) {}

    struct ProgressHeard {
        cores::Progress last{};
        infra::Tally count{};
    };

    struct ForecastHeard {
        app::LoadEstimate last{};
        proto::CorrelationTag tag{};
        infra::Tally count{};
    };

    struct Counters {
        std::uint32_t pump_calls{};
        std::uint32_t root_arms_refused{};
        std::uint32_t bootcore_cancels{};
        std::uint32_t help_rearms{};
        std::uint32_t status_bar_paints{};
        std::uint32_t info_refusals{};
        std::uint32_t progress_refusals{};
        infra::Tally page_refusals{};
        std::uint32_t close_refusals{};
        std::uint32_t invalidations{};
        std::uint32_t show_edges{};
        std::uint32_t overlay_trades{};
        std::uint32_t progress_masked{};
        std::uint32_t bt_refusals{};
        infra::Tally sdram_ask_refusals{};
        std::uint32_t auto_pops{};
        std::uint32_t cell_refusals{};
        std::uint32_t cheat_opens{};
        std::uint32_t cheat_open_failures{};
        std::uint32_t conf_str_reparses{};
        std::uint32_t conf_str_parse_failures{};
        std::uint32_t conf_str_truncations{};
        std::uint32_t status_cell_reads{};
    };

    [[nodiscard]] Counters counters() const noexcept;

    [[nodiscard]] ProgressHeard progress_heard() const noexcept { return progress_heard_; }

    [[nodiscard]] ForecastHeard forecast_heard() const noexcept { return forecast_heard_; }

    void count_pump() noexcept { ++pumps_; }

    void refuse_root_arm() noexcept { ++root_refusals_; }

    void count_bootcore_cancel() noexcept { ++bootcore_cancels_; }

    void count_help_rearm() noexcept { ++help_rearms_; }

    void refuse_close() noexcept { ++close_refusals_; }

    void count_invalidation() noexcept { ++invalidations_; }

    void count_overlay_trade() noexcept { ++overlay_trades_; }

    void count_progress_masked() noexcept { ++progress_masked_; }

    void refuse_info() noexcept { ++info_refusals_; }

    void refuse_progress() noexcept { ++progress_refusals_; }

    void refuse_bt() noexcept { ++bt_refusals_; }

    void heard_progress(cores::Progress progress) noexcept {
        progress_heard_.last = progress;
        progress_heard_.count.add();
    }

    void heard_forecast(app::LoadEstimate estimate, proto::CorrelationTag tag) noexcept {
        forecast_heard_.last = estimate;
        forecast_heard_.tag = tag;
        forecast_heard_.count.add();
    }

private:
    Wiring w_;
    ProgressHeard progress_heard_{};
    ForecastHeard forecast_heard_{};
    std::uint32_t pumps_ = 0;
    std::uint32_t root_refusals_ = 0;
    std::uint32_t bootcore_cancels_ = 0;
    std::uint32_t help_rearms_ = 0;
    std::uint32_t close_refusals_ = 0;
    std::uint32_t invalidations_ = 0;
    std::uint32_t overlay_trades_ = 0;
    std::uint32_t progress_masked_ = 0;
    std::uint32_t info_refusals_ = 0;
    std::uint32_t progress_refusals_ = 0;
    std::uint32_t bt_refusals_ = 0;
};

}
