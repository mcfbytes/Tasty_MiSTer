// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/spi_osd_rows.h"

#include <span>

#include "proto/link/spi_frame.h"

namespace mister::app {

template <proto::OsdRow First>
proto::OsdRowCount SpiOsdRows<First>::backlog() const noexcept {
    TASTY_SEAT_BODY(SpiOsdRows);
    proto::OsdRowCount n{};
    const proto::OsdRowCount bound = surface_->visible_rows();
    for (proto::OsdRow r = First; bound.covers(r); r += proto::kOneOsdRow) {
        if (surface_->seq(r) != seen_[r])
            n += proto::kOneOsdRow;
    }
    return n;
}

template <proto::OsdRow First>
bool SpiOsdRows<First>::flush_one(hal::ISpiTransport& link) noexcept {
    TASTY_SEAT_BODY(SpiOsdRows);
    unsigned pending = 0;
    proto::OsdRow target{};
    infra::CellGen target_seq{};

    const proto::OsdRowCount bound = surface_->visible_rows();
    for (proto::OsdRow r = First; bound.covers(r); r += proto::kOneOsdRow) {
        const infra::CellGen s = surface_->seq(r);
        if (s == seen_[r])
            continue;
        if (++pending == 1 || (target < next_ && r >= next_)) {
            target = r;
            target_seq = s;
        }
    }
    if (pending == 0)
        return false;
    if (pending > tally_->backlog_hw)
        tally_->backlog_hw = pending;
    if (pending > 1)
        tally_->starved.add();

    const proto::OsdRow row = target;

    const std::uint32_t got = surface_->sample(row, scratch_);
    if (got == 0) {
        tally_->sample_refusals.add();
        return false;
    }
    next_ = row + proto::kOneOsdRow;
    proto::link::SpiFrame frame{link};
    const auto flushed = rows_.flush_row(
        frame,
        row,
        std::span<const std::uint8_t>(scratch_.b, sizeof scratch_.b)
    );
    (First < proto::OsdSurface::kStatusRow && row < proto::OsdSurface::kStatusRow
         ? tally_->page_rows_sent
         : tally_->status_rows_sent)
        .add();
    if (!flushed) {
        tally_->flush_failures.add();
        return true;
    }

    if (infra::CellGen{got} != target_seq) {
        tally_->commits_refused.add();
        return true;
    }
    seen_[row] = target_seq;
    tally_->rows_flushed.add();
    return true;
}

template class SpiOsdRows<proto::OsdRow{}>;
template class SpiOsdRows<proto::OsdSurface::kStatusRow>;

}
