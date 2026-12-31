// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/stage_route.h"
#include "car_sources.h"
#include "disk_act_counters.h"
#include "infra/json_out.h"
#include "infra/tally.h"
#include "proto/link/capture_tally.h"
#include "record_ctx.h"

namespace mister::fw {

struct DiskActSplit {
    infra::Tally ring{};
    infra::Tally link{};
    infra::Tally write_us{};
    infra::Tally play_us{};

    [[nodiscard]] static DiskActSplit of(const DiskActCounters& c) noexcept {
        if (!c.acts || !c.lane)
            return {};

        const std::uint32_t lane = c.lane->get();
        const std::uint32_t all = c.acts->get();
        return DiskActSplit{
            .ring = infra::Tally{lane},
            .link = infra::Tally{all > lane ? all - lane : 0u},
            .write_us = infra::Tally{c.write_us ? c.write_us->get() : 0u},
            .play_us = infra::Tally{c.play_us ? c.play_us->get() : 0u}
        };
    }
};

struct CarView {
    DiskActSplit floppy{};
    DiskActSplit ide{};
    DiskActSplit bus{};
    app::StageRoute stage{};
    proto::link::CaptureTally captures{};
};

constexpr void to_json(infra::JsonOut& o, const CarView& v) noexcept {
    o.field("r1fdd", v.floppy.ring);
    o.field("lnfdd", v.floppy.link);
    o.field("r1ide", v.ide.ring);
    o.field("lnide", v.ide.link);
    o.field("r1bus", v.bus.ring);
    o.field("lnbus", v.bus.link);
    o.field("wrfdd", v.floppy.write_us);
    o.field("plfdd", v.floppy.play_us);
    o.field("wride", v.ide.write_us);
    o.field("plide", v.ide.play_us);
    o.field("wrbus", v.bus.write_us);
    o.field("plbus", v.bus.play_us);
    o.field("stpost", v.stage.posts);
    o.field("stcopy", v.stage.copies);
    o.field("stfail", v.stage.failures);
    o.field("capok", v.captures.whole);
    o.field("capmiss", v.captures.lost);
    o.field("caplate", v.captures.stray);
}

struct CarRecord {
    static constexpr infra::JsonName kKey{"car"};
    using View = CarView;
    CarSources sources{};

    [[nodiscard]] std::optional<View> sample(const RecordCtx&) const noexcept {
        if (!sources.floppy.acts && !sources.ide.acts && !sources.bus.acts && !sources.stage)
            return std::nullopt;
        return View{
            .floppy = DiskActSplit::of(sources.floppy),
            .ide = DiskActSplit::of(sources.ide),
            .bus = DiskActSplit::of(sources.bus),
            .stage = sample_published(sources.stage).value_or(app::StageRoute{}),
            .captures = sample_published(sources.captures).value_or(proto::link::CaptureTally{})
        };
    }
};

}
