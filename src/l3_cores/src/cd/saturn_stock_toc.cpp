// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/cd/saturn_stock_toc.h"

namespace mister::cores::cd {

void SaturnStockToc::learn(const svc::disc::DiscGeometry& geom) noexcept {
    const svc::disc::Toc& toc = geom.toc;
    rows_ = {};
    toc.last.for_each_index([&](svc::TrackIndex i) {
        const svc::disc::Track& t = toc.tracks[i];
        rows_[i] = StockTrack{
            .start = HeadLba::of(t.start),
            .index1 = SectorCount::of(t.file_index1)
        };
    });
    if (const auto last = rows_.find(toc.last.next_index()))
        last->start = HeadLba::of(toc.end);
}

}
