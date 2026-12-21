// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hd/hd_backdrop_driver.h"

#include <utility>

#include "app/hd/hd_flip_holds.h"
#include "app/hd/hd_glass.h"
#include "app/log_clock.h"

namespace mister::app::hd {

void HdBackdropDriver::bind_scaler(hal::ScalerBuffers window) noexcept {
    sampler_.emplace(std::move(window));
}

void HdBackdropDriver::open(const HdTheme& theme) noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    scaler_.open(theme);
}

void HdBackdropDriver::restart(Instant now) noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    if (sampler_)
        sampler_->restart(now);
}

void HdBackdropDriver::note_applies(const HdOsdAsk& ask, Instant now) noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    if (sampler_)
        (void)sampler_->note_applies(ask.video_applies, now);
}

bool HdBackdropDriver::poll_due(Instant now) const noexcept {
    return sampler_ && sampler_->poll_due(now);
}

bool HdBackdropDriver::poll_stuck(Instant now) noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    if (!sampler_ || !sampler_->poll(now, false).stuck)
        return false;
    fail_stuck_();
    return true;
}

bool HdBackdropDriver::probing() const noexcept {
    return sampler_ && sampler_->probing();
}

infra::ParkTimeout HdBackdropDriver::probe_park_ms(Instant now) const noexcept {
    return sampler_ ? sampler_->park_ms(now) : infra::ParkTimeout{};
}

HdBackdropDriver::Bands HdBackdropDriver::bands(
    const HdPanelPainter::Frame& frame,
    HdPanelPainter& painter
) noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    switch (job_.step()) {
        case BackdropJob::Step::Scale: {
            const os::RawMonotonicClock::time_point t0 = now_();
            const HdRect box = job_.scale_band();
            scale_ += now_() - t0;
            if (job_.busy())
                return Bands::Moved;
            if (!box.is_empty())
                painter.mark_game(box);
            canvas_ = canvas_.next();
            gen_started_ = job_started_;
            w_.status.scale_us.note(us_of(scale_));
            w_.status.sample_us.note(w_.status.read_us.last + w_.status.scale_us.last);
            scale_ = {};
            return Bands::Moved;
        }
        case BackdropJob::Step::Copy: {
            const FlipBuffer t = job_.target();
            if (!frame.holds.owned(t, w_.clock.now()))
                return Bands::Waiting;
            const os::RawMonotonicClock::time_point t0 = now_();
            painter.copy_rect(t, job_.copy_band(), frame);
            copy_ += now_() - t0;
            if (job_.busy())
                return Bands::Moved;
            painter.take_game(t);
            frame.holds.set_gen(t, canvas_);
            painter.handoff(frame);
            w_.status.copy_us.note(us_of(copy_));
            copy_ = {};
            return Bands::Moved;
        }
        case BackdropJob::Step::Idle:
            break;
    }
    return Bands::Idle;
}

HdBackdropDriver::ReadResult HdBackdropDriver::read(
    Instant now,
    const HdPanelPainter::Frame& frame,
    const HdLayout& layout
) noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    if (!sampler_)
        return ReadResult::Idle;
    job_started_ = now;

    const bool refilled = canvas_ == fill_;
    const os::RawMonotonicClock::time_point t_read0 = now_();
    const auto img = job_.read(*sampler_, t_read0, job_canvas_(frame, layout), refilled);
    const os::RawMonotonicClock::time_point t_read1 = now_();
    w_.status.read_us.note(us_of(t_read1 - t_read0));
    if (img.stuck) {
        fail_stuck_();
        return ReadResult::Stuck;
    }
    w_.status.backdrop_w = img.live ? img.width : 0;
    w_.status.backdrop_h = img.live ? img.rgb.rows : PictureRows{};
    w_.status.stride_mib = img.stride_mib;
    w_.status.lowlat = img.lowlat;
    if (img.live && img.same && !refilled)
        w_.status.bd_same.add();
    if (!job_.busy())
        w_.status.sample_us.note(w_.status.read_us.last);
    return job_.busy() ? ReadResult::Scaling : ReadResult::Idle;
}

void HdBackdropDriver::begin_copy(
    FlipBuffer buffer,
    HdRect box,
    const HdPanelPainter::Frame& frame,
    const HdLayout& layout
) noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    job_.begin_copy(buffer, box, job_canvas_(frame, layout));
}

void HdBackdropDriver::abort() noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    job_.abort();
}

void HdBackdropDriver::reset_canvas() noexcept {
    TASTY_SEAT_BODY(HdBackdropDriver);
    job_.reset_canvas();
    canvas_ = canvas_.next();
    fill_ = canvas_;
}

void HdBackdropDriver::fail_stuck_() noexcept {
    w_.status.state = HdOsdStatus::State::Failed;
    w_.status.fail = HdOsdStatus::Fail::PortStuck;
}

BackdropJob::Canvas HdBackdropDriver::job_canvas_(
    const HdPanelPainter::Frame& frame,
    const HdLayout& layout
) noexcept {
    return BackdropJob::Canvas{
        .frame = frame.frame,
        .game = layout.game,
        .picture = layout.picture,
        .targets = frame.glass.targets(),
        .glass = frame.glass.bounds()
    };
}

os::RawMonotonicClock::time_point HdBackdropDriver::now_() const noexcept {
    const os::RawMonotonicClock::time_point now = w_.clock.now();
    return now < os::RawMonotonicClock::time_point{} ? os::RawMonotonicClock::time_point{} : now;
}

}
