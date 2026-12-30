// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>

#include "cores/mac/mac_cd_address.h"
#include "cores/mac/mcda_toc.h"
#include "infra/indexed_array.h"
#include "svc/disc/q_control.h"
#include "svc/disc/toc.h"
#include "svc/types.h"

namespace mister::cores::mac {

struct MacCdToc {
    struct Row {
        svc::disc::QControl control{};
        CdAddress start{};
    };

    infra::IndexedArray<Row, kMcdaTocTracks, svc::TrackIndex> rows{};
    svc::TrackCount count{1};
    CdAddress lead_out{};

    [[nodiscard]] static constexpr MacCdToc of(const svc::disc::Toc& toc) noexcept {
        constexpr svc::TrackCount kMost = svc::TrackCount::truncating(kMcdaTocTracks);
        MacCdToc out;
        out.count = std::min(toc.last, kMost).at_least_one();
        out.lead_out = CdAddress::of(toc.end);
        out.count.for_each_index([&](svc::TrackIndex i) {
            const svc::disc::Track& t = toc.tracks[i];
            out.rows[i] = Row{
                .control = svc::disc::QControl::of(t.type),
                .start = CdAddress::of(t.start)
            };
        });
        return out;
    }

    [[nodiscard]] constexpr const Row& row(svc::TrackIndex i) const noexcept {
        return rows[count.contains(i) ? i : count.last_index()];
    }

    [[nodiscard]] constexpr CdAddress boundary(svc::TrackIndex i) const noexcept {
        return count.contains(i) ? rows[i].start : lead_out;
    }
};

}
