// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>

#include "app/hd/backdrop_job.h"
#include "app/hd/backdrop_sampler.h"
#include "app/hd/backdrop_scaler.h"
#include "app/hd/canvas_gen.h"
#include "app/hd/hd_layout.h"
#include "app/hd/hd_osd_ask.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_panel_painter.h"
#include "app/hd/hd_theme.h"
#include "hal/scaler_buffers.h"
#include "infra/park_timeout.h"
#include "infra/seat.h"
#include "os/clock.h"

namespace mister::app::hd {

class HdBackdropDriver {
    TASTY_SEAT_RESIDENT(HdOsd);

public:
    using Instant = os::RawMonotonicClock::time_point;

    struct Wiring {
        const os::IClock& clock;
        HdOsdStatus& status;
    };

    enum class Bands : std::uint8_t { Idle, Moved, Waiting };

    enum class ReadResult : std::uint8_t { Idle, Scaling, Stuck };

    explicit HdBackdropDriver(Wiring w) noexcept : w_(std::move(w)) {}

    HdBackdropDriver(const HdBackdropDriver&) = delete;
    HdBackdropDriver& operator=(const HdBackdropDriver&) = delete;
    HdBackdropDriver(HdBackdropDriver&&) = delete;
    HdBackdropDriver& operator=(HdBackdropDriver&&) = delete;

    void bind_scaler(hal::ScalerBuffers window) noexcept;

    [[nodiscard]] bool samplable() const noexcept { return sampler_.has_value(); }

    void open(const HdTheme& theme) noexcept;

    void restart(Instant now) noexcept;
    void note_applies(const HdOsdAsk& ask, Instant now) noexcept;
    [[nodiscard]] bool poll_due(Instant now) const noexcept;

    [[nodiscard]] bool poll_stuck(Instant now) noexcept;
    [[nodiscard]] bool probing() const noexcept;
    [[nodiscard]] infra::ParkTimeout probe_park_ms(Instant now) const noexcept;

    [[nodiscard]] bool picture_pending() const noexcept {
        return sampler_ && !sampler_->stopped() && canvas_ == fill_;
    }

    [[nodiscard]] BackdropJob::Step job_step() const noexcept { return job_.step(); }

    [[nodiscard]] bool job_busy() const noexcept { return job_.busy(); }

    [[nodiscard]] bool job_committed() const noexcept { return job_.committed(); }

    [[nodiscard]] FlipBuffer job_target() const noexcept { return job_.target(); }

    [[nodiscard]] Bands bands(const HdPanelPainter::Frame& frame, HdPanelPainter& painter) noexcept;

    [[nodiscard]] ReadResult read(
        Instant now,
        const HdPanelPainter::Frame& frame,
        const HdLayout& layout
    ) noexcept;

    void begin_copy(
        FlipBuffer buffer,
        HdRect box,
        const HdPanelPainter::Frame& frame,
        const HdLayout& layout
    ) noexcept;
    void abort() noexcept;

    void reset_canvas() noexcept;

    [[nodiscard]] CanvasGen fill_gen() const noexcept { return fill_; }

    [[nodiscard]] Instant gen_started() const noexcept { return gen_started_; }

private:
    void fail_stuck_() noexcept;
    [[nodiscard]] BackdropJob::Canvas job_canvas_(
        const HdPanelPainter::Frame& frame,
        const HdLayout& layout
    ) noexcept;
    [[nodiscard]] Instant now_() const noexcept;

    Wiring w_;
    std::optional<BackdropSampler> sampler_{};
    BackdropScaler scaler_{};
    BackdropJob job_{scaler_};
    CanvasGen canvas_{};
    CanvasGen fill_{};
    Instant job_started_{};
    Instant gen_started_{};
    std::chrono::nanoseconds scale_{};
    std::chrono::nanoseconds copy_{};
};

}
