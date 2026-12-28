// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_port.h"

#include <memory>
#include <optional>
#include <utility>

#include "infra/seat_owner_diag.h"
#include "infra/seat_owner_ui.h"
#include "infra/xthread/demand_status.h"

namespace mister::ui {

bool StatusPort::pump(app::StatusDemand wanted) noexcept {
    TASTY_SEAT_BODY(StatusPort);
    wanted_ = wanted;
    wiring_.vitals.want(wanted);
    bool moved = false;
    if (std::optional<app::HostVitals> v = wiring_.vitals.take()) {
        vitals_ = *v;
        moved = true;
    }
    if (wiring_.services) {
        const app::ServicesViewCell& cell = *wiring_.services;
        if (std::optional<app::ServicesView> s = services_reader_.take_if_changed(cell)) {
            services_ = *s;
            moved = true;
        }
    }

    if (wiring_.ini_problems)
        take_ini_problems_(*wiring_.ini_problems);

    if (!wanted.wants_vitals())
        return moved;
    if (wiring_.rss) {
        if (std::optional<proto::FileSize> r = rss_reader_.take_if_changed(*wiring_.rss))
            rss_ = *r;
    }
    if (wiring_.link_counters) {
        const app::DiagCountersCell& cell = *wiring_.link_counters;
        if (std::optional<app::DiagCounters> c = counters_reader_.take_if_changed(cell))
            link_counters_ = *c;
    }
    if (wiring_.video) {
        if (std::optional<app::VideoPumpStats> s = video_reader_.take_if_changed(*wiring_.video))
            video_ = *s;
    }
    if (wiring_.osd_status) {
        const app::hd::HdOsdStatusCell& cell = *wiring_.osd_status;
        if (std::optional<app::hd::HdOsdStatus> s = osd_reader_.take_if_changed(cell))
            osd_status_ = *s;
    }
    return moved;
}

void StatusPort::take_ini_problems_(const app::IniProblemsCell& cell) noexcept {
    TASTY_SEAT_BODY(StatusPort);
    if (!ini_problems_reader_.unread(cell))
        return;
    if (!ini_problems_scratch_)
        ini_problems_scratch_ = std::make_unique<app::IniProblems>();
    if (ini_problems_reader_.take_if_changed(cell, *ini_problems_scratch_))
        std::swap(ini_problems_, ini_problems_scratch_);
}

bool StatusPort::pending() const noexcept {
    TASTY_SEAT_BODY(StatusPort);
    if (wiring_.vitals.pending())
        return true;
    return wiring_.services && services_reader_.unread(*wiring_.services);
}

}

namespace mister::infra::xthread {

template class DemandViewer<app::StatusDemand, seat_owner::Ui, app::HostVitals, seat_owner::Diag>;

}
