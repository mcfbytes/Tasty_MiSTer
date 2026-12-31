// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <utility>

#include "app/hd/canvas_gen.h"
#include "app/hd/flip_buffer.h"
#include "app/hd/hd_badge_view.h"
#include "app/hd/hd_dirty.h"
#include "app/hd/hd_dirty_ledger.h"
#include "app/hd/hd_layout.h"
#include "app/hd/hd_osd_ask.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_visible_stats.h"
#include "app/hd/px_plane.h"
#include "infra/cell_gen.h"
#include "infra/seat.h"
#include "os/clock.h"

namespace mister::hal {
class FpgaMemory;
}

namespace mister::app::hd {

class HdFlipHolds;
class HdGlass;
class HdRaster;
struct HdSurface;

class HdPanelPainter {
    TASTY_SEAT_RESIDENT(HdOsd);

public:
    using Instant = os::RawMonotonicClock::time_point;

    struct Frame {
        PxPlane frame{};
        const HdSurface& surface;
        HdGlass& glass;
        HdFlipHolds& holds;
        hal::FpgaMemory& slots;
        bool compose = true;
    };

    struct Wiring {
        const os::IClock& clock;
        HdOsdStatus& status;
        HdVisibleStats& vis;
    };

    struct Mark {
        bool changed = false;
        bool wrote = false;
    };

    explicit HdPanelPainter(Wiring w) noexcept : w_(std::move(w)) {}

    HdPanelPainter(const HdPanelPainter&) = delete;
    HdPanelPainter& operator=(const HdPanelPainter&) = delete;
    HdPanelPainter(HdPanelPainter&&) = delete;
    HdPanelPainter& operator=(HdPanelPainter&&) = delete;

    [[nodiscard]] bool asked(infra::CellGen gen) const noexcept;
    [[nodiscard]] bool owed(infra::CellGen gen, const HdBadgeView& view) const noexcept;

    [[nodiscard]] bool canvas_fresh(CanvasGen fill) const noexcept;

    void reset_epoch(const HdLayout& layout) noexcept;
    void reset_drawn() noexcept;
    void note_drawn(infra::CellGen gen, const HdBadgeView& view, CanvasGen fill) noexcept;

    [[nodiscard]] HdDirty render(
        HdRaster& raster,
        const HdOsdAsk& ask,
        const HdBadgeView& view,
        PxPlane panel
    ) noexcept;

    [[nodiscard]] bool spills(const HdDirty& dirty, const HdLayout& layout) const noexcept;

    [[nodiscard]] Mark mark(
        const HdOsdAsk& ask,
        const HdLayout& layout,
        const HdDirty& dirty,
        const Frame& frame,
        Instant at
    ) noexcept;

    [[nodiscard]] bool stale(FlipBuffer buffer) const noexcept;
    [[nodiscard]] bool cards_stale(FlipBuffer buffer) const noexcept;
    [[nodiscard]] bool game_stale(FlipBuffer buffer) const noexcept;
    [[nodiscard]] HdRect game_box(FlipBuffer buffer) const noexcept;
    void mark_game(HdRect box) noexcept;
    void take_game(FlipBuffer buffer) noexcept;
    void take_all(FlipBuffer buffer) noexcept;

    [[nodiscard]] bool copy_stale(const Frame& frame, Instant at) noexcept;

    void place(const Frame& frame, Instant at, bool wrote = false) noexcept;

    void copy_rect(FlipBuffer buffer, HdRect rect, const Frame& frame) noexcept;

    void handoff(const Frame& frame) noexcept;

private:
    struct Drawn {
        infra::CellGen gen{};
        HdBadgeView view{};
        CanvasGen fill{};
    };

    Wiring w_;
    HdDirtyLedger ledger_{};

    std::optional<Drawn> drawn_{};
};

}
