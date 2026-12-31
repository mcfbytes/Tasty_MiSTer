// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "app/hd/backdrop_job.h"
#include "app/hd/canvas_gen.h"
#include "app/hd/front_end_logo.h"
#include "app/hd/hd_backdrop_driver.h"
#include "app/hd/hd_badge_view.h"
#include "app/hd/hd_canvas.h"
#include "app/hd/hd_flip_holds.h"
#include "app/hd/hd_flip_slot.h"
#include "app/hd/hd_frame_rate.h"
#include "app/hd/hd_glass.h"
#include "app/hd/hd_layout.h"
#include "app/hd/hd_motion.h"
#include "app/hd/hd_osd_ask.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_panel_painter.h"
#include "app/hd/hd_raster.h"
#include "app/hd/hd_theme.h"
#include "app/hd/hd_themes.h"
#include "app/hd/hd_tick_pacer.h"
#include "app/hd/hd_visible_stats.h"
#include "hal/fpga_memory.h"
#include "infra/cell_gen.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/deadline.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app::hd {

class HdRenderer {
    TASTY_SEAT_RESIDENT(HdOsd);

public:
    static constexpr std::chrono::nanoseconds kDeadlineNs{10'000'000'000};
    static constexpr std::size_t kMaxFrameBytes = 4u * 1024u * 1024u;

    static constexpr std::chrono::nanoseconds kSliceNs{2'000'000};

    static constexpr std::chrono::nanoseconds kPictureHold{120'000'000};

    struct Wiring {
        const os::IClock& clock;
        const HdOsdAskCell& ask;
        HdOsdStatusCell& status;

        infra::OptRef<const svc::Vfs> vfs{};
    };

    struct Frame {
        HdFlipChannel& flips;
        hal::FpgaMemory mem;
        HdRasters rasters;
    };

    explicit HdRenderer(Wiring w, HdFrameRate fps = kHdDefaultFrameRate) noexcept
        : HdRenderer(std::move(w), std::nullopt, fps) {}

    HdRenderer(
        Wiring w,
        std::optional<Frame> frame,
        HdFrameRate fps = kHdDefaultFrameRate
    ) noexcept;
    HdRenderer(const HdRenderer&) = delete;
    HdRenderer& operator=(const HdRenderer&) = delete;
    HdRenderer(HdRenderer&&) = delete;
    HdRenderer& operator=(HdRenderer&&) = delete;

    void bind_scaler(hal::ScalerBuffers window) noexcept;

    void set_fps(HdFrameRate fps) noexcept;

    void set_look(HdLook look) noexcept;

    void set_knobs(HdRenderKnobs knobs) noexcept;

    void begin() noexcept;
    void serve() noexcept;
    [[nodiscard]] bool idle() const noexcept;
    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept;
    void release() noexcept;

    [[nodiscard]] std::uint64_t ticks() const noexcept { return ticks_; }

    [[nodiscard]] const HdOsdStatus& status() const noexcept { return st_; }

    [[nodiscard]] BackdropJob::Step job_step() const noexcept { return driver_.job_step(); }

    [[nodiscard]] HdLook look() const noexcept { return look_; }

    [[nodiscard]] const HdRenderKnobs& knobs() const noexcept { return knobs_; }

private:
    void publish_() noexcept;
    [[nodiscard]] os::RawMonotonicClock::time_point now_() const noexcept;
    [[nodiscard]] bool ask_moved_() const noexcept;
    [[nodiscard]] bool panel_asked_() const noexcept;
    [[nodiscard]] bool panel_owed_() const noexcept;

    [[nodiscard]] HdBadgeView view_() const noexcept;
    void step_motion_(os::RawMonotonicClock::time_point now) noexcept;

    [[nodiscard]] bool motion_due_at_(os::RawMonotonicClock::time_point now) const noexcept;
    [[nodiscard]] std::optional<FlipBuffer> flip_target_(HdFlipHolds::Instant now) const noexcept;
    [[nodiscard]] bool flip_wanted_() const noexcept;
    [[nodiscard]] bool can_progress_(os::RawMonotonicClock::time_point now) const noexcept;

    [[nodiscard]] bool awaits_picture_(os::RawMonotonicClock::time_point now) const noexcept;

    [[nodiscard]] bool tick_due_(os::RawMonotonicClock::time_point now) const noexcept;
    [[nodiscard]] std::optional<HdFlipHolds::Span> wait_ns_(
        HdFlipHolds::Instant now
    ) const noexcept;
    [[nodiscard]] bool ensure_frame_() noexcept;

    void refuse_surface_() noexcept;
    void close_job_() noexcept;
    [[nodiscard]] std::unique_ptr<HdRaster>& raster_of_(HdTemplateId tmpl) noexcept;
    [[nodiscard]] std::unique_ptr<HdRaster>& raster_() noexcept;
    [[nodiscard]] bool retheme_(HdLook look) noexcept;

    void follow_knobs_(const HdRenderKnobs& knobs) noexcept;
    void draw_() noexcept;
    void start_epoch_(const HdLayout& layout) noexcept;

    [[nodiscard]] bool card_() const noexcept;

    [[nodiscard]] bool samples_() const noexcept;

    [[nodiscard]] HdPanelPainter::Frame paint_frame_(bool compose) noexcept;
    void place_(HdFlipHolds::Instant at, bool wrote = false) noexcept;
    [[nodiscard]] bool flip_(HdFlipHolds::Instant at) noexcept;
    [[nodiscard]] bool slice_(os::RawMonotonicClock::time_point now) noexcept;
    [[nodiscard]] bool read_(os::RawMonotonicClock::time_point now) noexcept;
    void visible_(os::RawMonotonicClock::time_point now, bool by_flip) noexcept;
    [[nodiscard]] PxPlane frame_plane_() noexcept;

    Wiring w_;
    HdTickPacer pacer_;

    os::Deadline picture_due_{os::Deadline::immediate()};

    os::Deadline motion_due_{os::Deadline::immediate()};
    HdMotion motion_{};
    os::RawMonotonicClock::time_point motion_began_{};
    bool moving_ = false;
    HdOsdAskCell::Reader reader_{};
    HdOsdAsk ask_{};
    bool up_ = false;
    bool raster_open_ = false;
    bool scaler_uio_ = false;
    bool epoch_valid_ = false;
    bool pending_ = false;
    bool deadline_ = false;
    bool unfit_ = false;
    std::uint64_t ticks_ = 0;
    HdEpoch epoch_seen_{};
    FlipSeq seq_{};
    HdOsdStatus st_{};
    HdLook look_{};
    HdRenderKnobs knobs_{};
    HdTheme theme_ = hd_theme_tokens(HdLook{});
    HdVisibleStats vis_{};
    HdCanvas canvas_;
    HdPanelPainter painter_;
    HdBackdropDriver driver_;

    std::optional<HdFlipHolds> holds_{};
    std::optional<hal::FpgaMemory> slots_{};
    HdRasters rasters_{};
    HdGlass glass_{};
    std::vector<std::uint16_t> frame_{};
    HdLayout layout_{};
    CanvasGen shown_gen_{};
    std::optional<os::RawMonotonicClock::time_point> pending_stamp_{};
};

}
