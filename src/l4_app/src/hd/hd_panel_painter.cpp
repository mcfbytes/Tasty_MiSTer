// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hd/hd_panel_painter.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "app/hd/hd_flip_holds.h"
#include "app/hd/hd_glass.h"
#include "app/hd/hd_raster.h"
#include "app/hd/hd_surface.h"
#include "app/hd/slot_pixels.h"
#include "app/log_clock.h"
#include "hal/aperture_span.h"
#include "hal/fpga_memory.h"
#include "hal/scaler_buffers.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"

namespace mister::app::hd {
namespace {

constexpr std::array<HdDirtyLedger::Region, 2> kCards{
    HdDirtyLedger::Region::Panel,
    HdDirtyLedger::Region::Band
};

constexpr std::size_t kWidenChunk = 128;

[[nodiscard]] os::RawMonotonicClock::time_point now_of(const os::IClock& clock) noexcept {
    const os::RawMonotonicClock::time_point now = clock.now();
    return now < os::RawMonotonicClock::time_point{} ? os::RawMonotonicClock::time_point{} : now;
}

[[nodiscard]] StatusMicros span_us(
    os::RawMonotonicClock::time_point from,
    os::RawMonotonicClock::time_point to
) noexcept {
    return us_of(to - from);
}

[[nodiscard]] bool same_view(const HdBadgeView& a, const HdBadgeView& b) noexcept {
    return a.badge == b.badge && a.slots == b.slots && a.motion == b.motion;
}

[[nodiscard]] PixelCount in_place_px(const HdSurface& surface) noexcept {
    constexpr std::uint64_t kQuarterDivisor = 4;
    if (surface.slots.live_writes == hal::LiveWrites::Tear)
        return PixelCount{};
    return surface.size().area() / kQuarterDivisor;
}

}

bool HdPanelPainter::asked(infra::CellGen gen) const noexcept {
    return !drawn_ || drawn_->gen != gen;
}

bool HdPanelPainter::owed(infra::CellGen gen, const HdBadgeView& view) const noexcept {
    if (asked(gen))
        return true;
    return !same_view(view, drawn_->view);
}

bool HdPanelPainter::canvas_fresh(CanvasGen fill) const noexcept {
    return !drawn_ || drawn_->fill != fill;
}

void HdPanelPainter::reset_epoch(const HdLayout& layout) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    ledger_.reset(layout.panel, layout.band, hd_beside_panel(layout));
    drawn_.reset();
}

void HdPanelPainter::reset_drawn() noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    drawn_.reset();
}

void HdPanelPainter::note_drawn(
    infra::CellGen gen,
    const HdBadgeView& view,
    CanvasGen fill
) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    drawn_ = Drawn{gen, view, fill};
}

HdDirty HdPanelPainter::render(
    HdRaster& raster,
    const HdOsdAsk& ask,
    const HdBadgeView& view,
    PxPlane panel
) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    return raster.render(ask.page, view, panel);
}

bool HdPanelPainter::spills(const HdDirty& dirty, const HdLayout& layout) const noexcept {
    if (layout.band.is_empty())
        return false;
    const HdRect menu = hd_menu_box(layout);
    for (std::uint8_t i = 0; i < dirty.count && i < dirty.rects.size(); ++i) {
        const HdRect drawn = dirty.rects[i].placed_in(menu);
        const HdRect over = drawn.intersect(layout.game);
        if (!over.is_empty())
            return true;
    }
    return false;
}

HdPanelPainter::Mark HdPanelPainter::mark(
    const HdOsdAsk& ask,
    const HdLayout& layout,
    const HdDirty& dirty,
    const HdPanelPainter::Frame& frame,
    Instant at
) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    (void)ask;
    const HdSurface& s = frame.surface;
    const HdRect menu = hd_menu_box(layout);

    struct Box {
        HdDirtyLedger::Region region = HdDirtyLedger::Region::Panel;
        HdRect r{};
    };

    std::array<Box, kCards.size() * HdDirty::kMaxRects> boxes{};
    std::uint8_t n = 0;
    bool each_fits = true;
    const PixelCount max_px = in_place_px(s);
    for (std::uint8_t i = 0; i < dirty.count && i < dirty.rects.size(); ++i) {
        const HdRect drawn = dirty.rects[i].placed_in(menu);
        for (const HdDirtyLedger::Region region : kCards) {
            const HdRect card = region == HdDirtyLedger::Region::Band ? layout.band : layout.panel;
            const HdRect clipped = drawn.intersect(card).intersect(s.bounds());
            if (clipped.is_empty())
                continue;
            if (pixels_of(clipped) > max_px)
                each_fits = false;
            boxes[n++] = Box{region, clipped};
        }
    }
    bool wrote = false;
    for (std::uint8_t i = 0; i < n; ++i) {
        ledger_.mark(boxes[i].region, boxes[i].r);
        if (each_fits)
            wrote = copy_stale(frame, at) || wrote;
    }
    return Mark{.changed = n > 0, .wrote = wrote};
}

bool HdPanelPainter::stale(FlipBuffer buffer) const noexcept {
    return game_stale(buffer) || cards_stale(buffer);
}

bool HdPanelPainter::cards_stale(FlipBuffer buffer) const noexcept {
    for (const HdDirtyLedger::Region r : kCards) {
        const HdRect box = ledger_.peek(buffer, r);
        if (!box.is_empty())
            return true;
    }
    return false;
}

bool HdPanelPainter::game_stale(FlipBuffer buffer) const noexcept {
    return !ledger_.peek(buffer, HdDirtyLedger::Region::Game).is_empty();
}

HdRect HdPanelPainter::game_box(FlipBuffer buffer) const noexcept {
    return ledger_.peek(buffer, HdDirtyLedger::Region::Game);
}

void HdPanelPainter::mark_game(HdRect box) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    ledger_.mark(HdDirtyLedger::Region::Game, box);
}

void HdPanelPainter::take_game(FlipBuffer buffer) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    (void)ledger_.take(buffer, HdDirtyLedger::Region::Game);
}

void HdPanelPainter::take_all(FlipBuffer buffer) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    for (const HdDirtyLedger::Region r :
         {HdDirtyLedger::Region::Panel, HdDirtyLedger::Region::Band, HdDirtyLedger::Region::Game})
        (void)ledger_.take(buffer, r);
}

bool HdPanelPainter::copy_stale(const HdPanelPainter::Frame& frame, Instant at) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    const PixelCount max_px = in_place_px(frame.surface);
    bool wrote = false;
    for (const FlipBuffer b : kFlipBuffers) {
        for (const HdDirtyLedger::Region r : kCards) {
            const HdRect box = ledger_.peek(b, r);
            if (box.is_empty())
                continue;
            if (!frame.holds.owned(b, at) && pixels_of(box) > max_px)
                continue;
            copy_rect(b, ledger_.take(b, r), frame);
            wrote = true;
        }
    }
    return wrote;
}

void HdPanelPainter::place(const HdPanelPainter::Frame& frame, Instant at, bool wrote) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    if (copy_stale(frame, at) || wrote)
        handoff(frame);
}

void HdPanelPainter::copy_rect(
    FlipBuffer buffer,
    HdRect rect,
    const HdPanelPainter::Frame& frame
) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    const HdSurface& s = frame.surface;
    if (!s.bounds().contains(rect))
        return;
    const std::optional<PxPlane> box = frame.frame.sub(rect);
    if (!box)
        return;
    const std::size_t bytes = s.slot_bytes();
    const hal::ApertureSpan dst = frame.slots.lend(
        infra::ByteOffset{buffer.in(s.slots.offset)},
        infra::ByteCount{bytes}
    );
    const bool widen = s.slots.layout != kCanvasLayout;
    const auto put = [&](std::int32_t x, std::int32_t y, std::span<const std::uint16_t> px) {
        const std::size_t at = s.slot_byte_offset(
            static_cast<std::uint32_t>(x),
            static_cast<std::uint32_t>(y)
        );
        if (!widen) {
            hal::copy_wide(dst.sub(infra::ByteOffset{at}), std::as_bytes(px));
            return;
        }

        std::array<std::uint32_t, kWidenChunk> wide{};
        for (std::size_t done = 0; done < px.size(); done += wide.size()) {
            const std::span<const std::uint16_t> part = px.subspan(done).first(
                std::min(wide.size(), px.size() - done)
            );
            const std::span<std::uint32_t> out = std::span{wide}.first(part.size());
            widen_565_row(part, out, s.slots.layout.order);
            const infra::ByteOffset chunk{at + s.slot_pixel_bytes().span(done)};
            hal::copy_wide(dst.sub(chunk), std::as_bytes(out));
        }
    };
    const bool glass = frame.compose;
    for (std::int32_t y = 0; y < rect.h; ++y) {
        const auto row = box->row(PlaneRow{y}).first(static_cast<std::size_t>(rect.w));
        const std::int32_t at_y = rect.y + y;
        const HdRect g = glass ? frame.glass.span_at(at_y, rect.x, rect.x + rect.w) : HdRect{};
        if (g.is_empty()) {
            put(rect.x, at_y, row);
            continue;
        }
        const auto left = static_cast<std::size_t>(g.x - rect.x);
        const auto mid = static_cast<std::size_t>(g.w);
        if (left > 0)
            put(rect.x, at_y, row.first(left));
        put(g.x, at_y, frame.glass.compose(row.subspan(left, mid), g.x, at_y));
        if (left + mid < row.size())
            put(g.x + g.w, at_y, row.subspan(left + mid));
    }
    w_.vis.copied(
        s.slot_pixel_bytes().span(static_cast<std::size_t>(rect.w))
        * static_cast<std::size_t>(rect.h)
    );
}

void HdPanelPainter::handoff(const HdPanelPainter::Frame& frame) noexcept {
    TASTY_SEAT_BODY(HdPanelPainter);
    const os::RawMonotonicClock::time_point t0 = now_of(w_.clock);
    if (!frame.slots.scanout_handoff())
        w_.status.flush_fails.add();
    w_.status.flush_us.note(span_us(t0, now_of(w_.clock)));
}

}
