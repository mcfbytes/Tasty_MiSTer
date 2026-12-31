// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/disk_lane_route.h"
#include "infra/json_out.h"
#include "infra/opt_ref.h"
#include "record_ctx.h"

namespace mister::fw {

struct DlaneView {
    app::DiskLaneRoute lane{};
};

constexpr void to_json(infra::JsonOut& o, const DlaneView& v) noexcept {
    o.field("bound", v.lane.bound);
    o.field("req", v.lane.requests);
    o.field("rep", v.lane.repeats);
    o.field("bad", v.lane.bad);
    o.field("skip", v.lane.skips);
    o.field("rd", v.lane.reads);
    o.field("fill", v.lane.filler);
    o.field("late", v.lane.late_filler);
    o.field("ahm", v.lane.ahead_made);
    o.field("ahh", v.lane.ahead_hit);
    o.field("wr", v.lane.writes);
    o.field("cre", v.lane.creates);
    o.field("disc", v.lane.discards);
    o.field("wfail", v.lane.write_fails);
    o.field("drop", v.lane.dropped);
    o.field("total", v.lane.wrong_total);
    o.field("wdrawn", v.lane.withdrawn);
    o.field("stray", v.lane.strays);
    o.field("cut", v.lane.cut);
    o.field("lost", v.lane.lost);
    o.field("lidle", v.lane.left_idle);
    o.field("stuck", v.lane.stuck);
    o.field("rev", v.lane.revoked);
    o.field("refus", v.lane.bind_refusals);
    o.field("wmax", v.lane.wait_max.count());
    o.field("hmax", v.lane.hold_max.count());
}

struct DlaneRecord {
    static constexpr infra::JsonName kKey{"dlane"};
    using View = DlaneView;
    infra::OptRef<const app::DiskLaneRouteCell> route{};

    [[nodiscard]] std::optional<View> sample(const RecordCtx&) const noexcept {
        const std::optional<app::DiskLaneRoute> lane = sample_published(route);
        if (!lane)
            return std::nullopt;
        return View{.lane = *lane};
    }
};

}
