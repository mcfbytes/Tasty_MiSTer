// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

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

    explicit MenuDiagnostics(Wiring w) noexcept : w_(std::move(w)) {}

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
        infra::Tally pump_calls{};
        infra::Tally root_arms_refused{};
        infra::Tally bootcore_cancels{};
        infra::Tally help_rearms{};
        infra::Tally status_bar_paints{};
        infra::Tally info_refusals{};
        infra::Tally progress_refusals{};
        infra::Tally page_refusals{};
        infra::Tally close_refusals{};
        infra::Tally invalidations{};
        infra::Tally show_edges{};
        infra::Tally overlay_trades{};
        infra::Tally progress_masked{};
        infra::Tally bt_refusals{};
        infra::Tally sdram_ask_refusals{};
        infra::Tally auto_pops{};
        infra::Tally cell_refusals{};
        infra::Tally cheat_opens{};
        infra::Tally cheat_open_failures{};
        infra::Tally conf_str_reparses{};
        infra::Tally conf_str_parse_failures{};
        infra::Tally conf_str_truncations{};
        infra::Tally status_cell_reads{};
    };

    [[nodiscard]] Counters counters() const noexcept;

    [[nodiscard]] ProgressHeard progress_heard() const noexcept { return progress_heard_; }

    [[nodiscard]] ForecastHeard forecast_heard() const noexcept { return forecast_heard_; }

    void count_pump() noexcept { pumps_.add(); }

    void refuse_root_arm() noexcept { root_refusals_.add(); }

    void count_bootcore_cancel() noexcept { bootcore_cancels_.add(); }

    void count_help_rearm() noexcept { help_rearms_.add(); }

    void refuse_close() noexcept { close_refusals_.add(); }

    void count_invalidation() noexcept { invalidations_.add(); }

    void count_overlay_trade() noexcept { overlay_trades_.add(); }

    void count_progress_masked() noexcept { progress_masked_.add(); }

    void refuse_info() noexcept { info_refusals_.add(); }

    void refuse_progress() noexcept { progress_refusals_.add(); }

    void refuse_bt() noexcept { bt_refusals_.add(); }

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
    infra::Tally pumps_{};
    infra::Tally root_refusals_{};
    infra::Tally bootcore_cancels_{};
    infra::Tally help_rearms_{};
    infra::Tally close_refusals_{};
    infra::Tally invalidations_{};
    infra::Tally overlay_trades_{};
    infra::Tally progress_masked_{};
    infra::Tally info_refusals_{};
    infra::Tally progress_refusals_{};
    infra::Tally bt_refusals_{};
};

}
