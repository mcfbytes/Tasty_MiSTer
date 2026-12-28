// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <utility>

#include "app/diag_counters.h"
#include "app/event.h"
#include "app/hd/hd_osd_status.h"
#include "app/host_vitals.h"
#include "app/ini_problems.h"
#include "app/services_view.h"
#include "app/types.h"
#include "app/video_pump_stats.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/seat_owner_diag.h"
#include "infra/seat_owner_ui.h"
#include "infra/xthread/demand_status.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::ui {

class StatusPort {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        app::HostVitalsChannel::Viewer vitals{};
        infra::OptRef<const app::ServicesViewCell> services{};
        infra::OptRef<const xthread::Telemetry<proto::FileSize, SeatTag::Diag>> rss{};
        std::optional<proto::FileSize> rss_ceiling{};
        infra::OptRef<const app::DiagCountersCell> link_counters{};
        infra::OptRef<const app::VideoStatsCell> video{};
        infra::OptRef<const app::hd::HdOsdStatusCell> osd_status{};

        infra::OptRef<const app::IniProblemsCell> ini_problems{};
    };

    explicit StatusPort(Wiring wiring) noexcept : wiring_(std::move(wiring)) {}

    StatusPort(const StatusPort&) = delete;
    StatusPort& operator=(const StatusPort&) = delete;

    bool pump(app::StatusDemand wanted) noexcept;

    [[nodiscard]] bool pending() const noexcept;

    void on(const app::Event::HostEdited& verdict, proto::CorrelationTag asked) noexcept {
        last_edit_ = verdict;
        last_tag_ = asked;
        restart_owed_ = restart_owed_ || app::moves_root(verdict.edit, verdict.verdict);
    }

    [[nodiscard]] bool restart_owed() const noexcept { return restart_owed_; }

    [[nodiscard]] std::optional<app::Event::HostEdited> answer_to(
        proto::CorrelationTag asked
    ) const noexcept {
        if (!asked || asked != last_tag_)
            return std::nullopt;
        return last_edit_;
    }

    [[nodiscard]] const std::optional<app::HostVitals>& vitals() const noexcept { return vitals_; }

    [[nodiscard]] const std::optional<app::ServicesView>& services() const noexcept {
        return services_;
    }

    [[nodiscard]] const std::optional<proto::FileSize>& rss() const noexcept { return rss_; }

    [[nodiscard]] std::optional<proto::FileSize> rss_ceiling() const noexcept {
        return wiring_.rss_ceiling;
    }

    [[nodiscard]] const std::optional<app::DiagCounters>& link_counters() const noexcept {
        return link_counters_;
    }

    [[nodiscard]] const std::optional<app::VideoPumpStats>& video() const noexcept {
        return video_;
    }

    [[nodiscard]] const std::optional<app::hd::HdOsdStatus>& osd_status() const noexcept {
        return osd_status_;
    }

    [[nodiscard]] const app::IniProblems* ini_problems() const noexcept {
        return ini_problems_.get();
    }

private:
    void take_ini_problems_(const app::IniProblemsCell& cell) noexcept;

    Wiring wiring_;

    app::StatusDemand wanted_{};
    app::ServicesViewCell::Reader services_reader_{};
    xthread::Telemetry<proto::FileSize, SeatTag::Diag>::Reader rss_reader_{};
    app::DiagCountersCell::Reader counters_reader_{};
    app::VideoStatsCell::Reader video_reader_{};
    app::hd::HdOsdStatusCell::Reader osd_reader_{};
    app::IniProblemsCell::Reader ini_problems_reader_{};
    std::optional<app::HostVitals> vitals_{};
    std::optional<app::ServicesView> services_{};
    std::optional<proto::FileSize> rss_{};
    std::optional<app::DiagCounters> link_counters_{};
    std::optional<app::VideoPumpStats> video_{};
    std::optional<app::hd::HdOsdStatus> osd_status_{};
    std::unique_ptr<app::IniProblems> ini_problems_{};
    std::unique_ptr<app::IniProblems> ini_problems_scratch_{};
    std::optional<app::Event::HostEdited> last_edit_{};
    proto::CorrelationTag last_tag_{};
    bool restart_owed_ = false;
};

}

namespace mister::infra::xthread {

extern template class DemandViewer<
    app::StatusDemand,
    seat_owner::Ui,
    app::HostVitals,
    seat_owner::Diag>;
}
