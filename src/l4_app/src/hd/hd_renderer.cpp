// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hd/hd_renderer.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "app/hd/hd_layout.h"
#include "app/hd/hd_theme.h"
#include "app/hd/hd_themes.h"
#include "app/log_clock.h"
#include "hal/fpga_memory.h"
#include "hal/scaler_buffers.h"

namespace mister::app::hd {
namespace {

[[nodiscard]] StatusMicros span_us(
    os::RawMonotonicClock::time_point from,
    os::RawMonotonicClock::time_point to
) noexcept {
    return us_of(to - from);
}

[[nodiscard]] HdOsdStatus::SlotsMapping slots_mapping_of(
    hal::FpgaMemory::Mapping mapping
) noexcept {
    switch (mapping) {
        case hal::FpgaMemory::Mapping::DevMem:
            return HdOsdStatus::SlotsMapping::DevMem;
        case hal::FpgaMemory::Mapping::Uio:
            return HdOsdStatus::SlotsMapping::Uio;
        case hal::FpgaMemory::Mapping::Fbdev:
            break;
    }
    return HdOsdStatus::SlotsMapping::Fbdev;
}

}

HdRenderer::HdRenderer(Wiring w, std::optional<Frame> frame, HdFrameRate fps) noexcept
    : w_(std::move(w)),
      pacer_(fps),
      canvas_(HdCanvas::Wiring{.clock = w_.clock}),
      painter_(HdPanelPainter::Wiring{.clock = w_.clock, .status = st_, .vis = vis_}),
      driver_(HdBackdropDriver::Wiring{.clock = w_.clock, .status = st_}) {
    knobs_.rate = fps;
    if (!frame)
        return;
    holds_.emplace(frame->flips);
    slots_ = std::move(frame->mem);
    rasters_ = std::move(frame->rasters);
}

void HdRenderer::bind_scaler(hal::ScalerBuffers window) noexcept {
    scaler_uio_ = window.uio_bound();
    driver_.bind_scaler(std::move(window));
}

void HdRenderer::set_fps(HdFrameRate fps) noexcept {
    pacer_.set_fps(fps);
    st_.fps = pacer_.fps();
    knobs_.rate = fps;
}

void HdRenderer::set_knobs(HdRenderKnobs knobs) noexcept {
    set_fps(knobs.rate);
    canvas_.set_logo(knobs.logo);
    knobs_ = knobs;
    theme_ = hd_theme_tokens(look_, knobs_.reading);
}

void HdRenderer::follow_knobs_(const HdRenderKnobs& knobs) noexcept {
    if (knobs.rate != knobs_.rate)
        set_fps(knobs.rate);
    if (knobs.logo != knobs_.logo) {
        canvas_.set_logo(knobs.logo);
        close_job_();
    }
    knobs_ = knobs;
}

void HdRenderer::set_look(HdLook look) noexcept {
    look_ = hd_look_index(look);
    theme_ = hd_theme_tokens(look_, knobs_.reading);
}

void HdRenderer::begin() noexcept {
    TASTY_SEAT_BODY(HdRenderer);
    up_ = true;
    st_ = {};
    st_.fps = pacer_.fps();
    if (slots_)
        st_.slots_map = slots_mapping_of(slots_->mapping());
    st_.scaler_uio = scaler_uio_;
    if (raster_() || driver_.samplable()) {
        driver_.open(theme_);
        if (raster_()) {
            if (!raster_()->open(theme_, HdLayout{})) {
                st_.state = HdOsdStatus::State::Failed;
                st_.fail = HdOsdStatus::Fail::RasterInit;
                publish_();
                return;
            }
            raster_open_ = true;
        }
    }
    st_.state = HdOsdStatus::State::Ready;
    st_.fail = HdOsdStatus::Fail::None;
    publish_();
}

void HdRenderer::serve() noexcept {
    TASTY_SEAT_BODY(HdRenderer);
    if (!up_ || st_.state == HdOsdStatus::State::Failed)
        return;

    const bool pixels = holds_ && slots_ && raster_open_;
    const os::RawMonotonicClock::time_point now = now_();
    if (pixels)
        holds_->collect(w_.clock.now());

    bool sampled = false;
    HdOsdAsk got{};
    if (reader_.take_if_changed(w_.ask, got)) {
        const bool opened = got.open && !ask_.open;
        const bool closed = !got.open && ask_.open;
        ask_ = got;
        unfit_ = false;
        st_.badge = got.badge;

        const bool reread = got.knobs && got.knobs->reading != knobs_.reading;
        if (got.knobs && *got.knobs != knobs_)
            follow_knobs_(*got.knobs);
        if (opened) {
            pacer_.resync();
            driver_.restart(now);
            picture_due_ = os::Deadline::at_point(now + kPictureHold);
        }
        if (closed) {
            close_job_();
            picture_due_ = os::Deadline::immediate();
        }
        const HdLook want = hd_look_index(got.look);

        const bool glass = want.opacity != look_.opacity
            || (want.display != look_.display && want.opacity < kHdOpacityMax);
        if ((want.layout != look_.layout || want.colors != look_.colors || glass || reread)
            && !retheme_(want))
            return;
        look_.display = want.display;
        sampled = true;
    }
    bool rolled = false;
    if (const auto w = vis_.roll(now)) {
        st_.window = *w;
        rolled = true;
    }

    if (!ask_.open) {
        st_.state = HdOsdStatus::State::Ready;
        st_.fail = HdOsdStatus::Fail::None;
        st_.fps = pacer_.fps();
        if (sampled || rolled)
            publish_();
        return;
    }
    if (pixels && driver_.samplable()) {
        driver_.note_applies(ask_, now);
        if (driver_.poll_due(now) && driver_.poll_stuck(now)) {
            st_.fps = pacer_.fps();
            publish_();
            return;
        }
    }
    if (!pixels) {
        if (!pacer_.due(now)) {
            if (sampled || rolled)
                publish_();
            return;
        }
        pacer_.advance(now);
        ++ticks_;
        st_.fps = pacer_.fps();
        st_.state = HdOsdStatus::State::Ready;
        st_.fail = HdOsdStatus::Fail::None;
        publish_();
        return;
    }
    draw_();
}

bool HdRenderer::idle() const noexcept {
    if (reader_.unread(w_.ask))
        return false;
    if (!up_ || !ask_.open || unfit_ || st_.state == HdOsdStatus::State::Failed)
        return true;
    const os::RawMonotonicClock::time_point now = now_();
    if (driver_.poll_due(now))
        return false;
    const bool pixels = holds_ && slots_ && raster_open_;
    if (pixels && holds_->returning())
        return false;
    if (!pixels || !epoch_valid_)
        return !pacer_.due(now);
    if (card_() && panel_owed_())
        return false;
    if (motion_due_at_(w_.clock.now()))
        return false;
    return !can_progress_(now);
}

infra::ParkTimeout HdRenderer::park_ms() const noexcept {
    constexpr infra::ParkTimeout kIdlePoll{1000};
    if (!up_ || !ask_.open || unfit_ || st_.state == HdOsdStatus::State::Failed)
        return kIdlePoll;
    const os::RawMonotonicClock::time_point now = now_();
    const bool pixels = holds_ && slots_ && raster_open_;
    const bool awaits = pixels && awaits_picture_(now);

    const bool paced = !(pixels && driver_.job_busy()) && !(awaits && driver_.probing());
    infra::ParkTimeout ms = paced ? pacer_.park_ms(now) : kIdlePoll;
    if (awaits)
        ms = infra::park_timeout_for(picture_due_.remaining(now), ms);
    if (pixels && epoch_valid_) {
        if (const auto wait = wait_ns_(w_.clock.now()))
            ms = infra::park_timeout_for(*wait, ms);
    }
    if (driver_.probing()) {
        const infra::ParkTimeout probe = driver_.probe_park_ms(now);
        if (probe < ms)
            ms = probe;
    }
    if (pixels && card_() && hd_page_moves(ask_.page)) {
        const auto at = w_.clock.now();
        const infra::ParkTimeout motion = motion_due_at_(at)
            ? infra::kNoWait
            : infra::park_timeout_for(motion_due_.remaining(at), ms);
        if (motion < ms)
            ms = motion;
    }
    return ms;
}

void HdRenderer::release() noexcept {
    TASTY_SEAT_BODY(HdRenderer);
    if (holds_)
        holds_->release_all();

    for (std::unique_ptr<HdRaster>& raster : rasters_) {
        if (raster)
            raster->close();
    }
    raster_open_ = false;
    close_job_();
    up_ = false;
    unfit_ = false;
    ask_.open = false;
    st_.state = HdOsdStatus::State::Off;
    publish_();
}

void HdRenderer::publish_() noexcept {
    w_.status.publish(st_);
}

os::RawMonotonicClock::time_point HdRenderer::now_() const noexcept {
    const os::RawMonotonicClock::time_point now = w_.clock.now();
    return now < os::RawMonotonicClock::time_point{} ? os::RawMonotonicClock::time_point{} : now;
}

bool HdRenderer::ask_moved_() const noexcept {
    return reader_.unread(w_.ask);
}

bool HdRenderer::panel_asked_() const noexcept {
    return painter_.asked(reader_.seen());
}

bool HdRenderer::panel_owed_() const noexcept {
    return painter_.owed(reader_.seen(), view_());
}

HdBadgeView HdRenderer::view_() const noexcept {
    return HdBadgeView{st_.badge, ask_.slots, motion_};
}

void HdRenderer::step_motion_(os::RawMonotonicClock::time_point now) noexcept {
    if (!hd_page_moves(ask_.page)) {
        motion_ = {};
        moving_ = false;
        return;
    }
    if (!moving_) {
        moving_ = true;
        motion_began_ = now;
        motion_due_ = os::Deadline::immediate();
    }
    if (!motion_due_.expired_at(now))
        return;
    motion_due_ = os::Deadline::at_point(now + HdMotion::kTick);
    motion_ = HdMotion::after(now - motion_began_);
}

bool HdRenderer::motion_due_at_(os::RawMonotonicClock::time_point now) const noexcept {
    return card_() && hd_page_moves(ask_.page) && (!moving_ || motion_due_.expired_at(now));
}

bool HdRenderer::flip_wanted_() const noexcept {
    if (!holds_)
        return false;
    const auto sent = holds_->last_sent();
    return !sent || painter_.stale(*sent);
}

std::optional<FlipBuffer> HdRenderer::flip_target_(HdFlipHolds::Instant now) const noexcept {
    if (const auto sent = holds_->last_sent())
        return sent->other();
    for (const FlipBuffer b : kFlipBuffers)
        if (holds_->owned(b, now) && !painter_.stale(b))
            return b;
    if (driver_.job_step() == BackdropJob::Step::Copy)
        return driver_.job_target();
    for (const FlipBuffer b : kFlipBuffers)
        if (holds_->owned(b, now))
            return b;
    return std::nullopt;
}

bool HdRenderer::awaits_picture_(os::RawMonotonicClock::time_point now) const noexcept {
    return !picture_due_.expired_at(now)
        && epoch_valid_
        && samples_()
        && !layout_.game.is_empty()
        && driver_.picture_pending();
}

bool HdRenderer::tick_due_(os::RawMonotonicClock::time_point now) const noexcept {
    return pacer_.due(now) && !(driver_.probing() && awaits_picture_(now));
}

bool HdRenderer::can_progress_(os::RawMonotonicClock::time_point now) const noexcept {
    switch (driver_.job_step()) {
        case BackdropJob::Step::Scale:
            return true;
        case BackdropJob::Step::Copy:
            return holds_->owned(driver_.job_target(), w_.clock.now());
        case BackdropJob::Step::Idle:
            break;
    }
    if (tick_due_(now))
        return true;
    if (awaits_picture_(now) || !flip_wanted_())
        return false;
    const auto at = w_.clock.now();
    const auto o = flip_target_(at);
    if (!o || !holds_->owned(*o, at))
        return false;
    const HdRect g = painter_.game_box(*o);
    return g.is_empty() || driver_.job_committed();
}

std::optional<HdFlipHolds::Span> HdRenderer::wait_ns_(HdFlipHolds::Instant now) const noexcept {
    std::optional<HdFlipHolds::Span> best{};
    const auto consider = [&](FlipBuffer b) noexcept {
        const auto until = holds_->latched_until(b, now);
        if (until && (!best || *until - now < *best))
            best = *until - now;
    };
    if (driver_.job_step() == BackdropJob::Step::Copy)
        consider(driver_.job_target());
    if (driver_.job_step() == BackdropJob::Step::Idle && flip_wanted_()) {
        if (const auto sent = holds_->last_sent()) {
            consider(sent->other());
        } else {
            for (const FlipBuffer b : kFlipBuffers)
                consider(b);
        }
    }
    return best;
}

bool HdRenderer::ensure_frame_() noexcept {
    const HdSurface& s = ask_.surface;
    const std::size_t bytes = s.slot_bytes();
    const bool stride_ok = s.slot_stride_ok();

    const bool fits = slots_
        && s.canvas_bytes() <= kMaxFrameBytes
        && static_cast<std::size_t>(s.slots.offset[0]) + bytes <= slots_->region().len
        && static_cast<std::size_t>(s.slots.offset[1]) + bytes <= slots_->region().len;
    if (s.size().empty() || !stride_ok || !fits) {
        refuse_surface_();
        return false;
    }
    const std::size_t px = s.canvas_pixels();
    if (frame_.size() != px)
        frame_.assign(px, 0);
    return true;
}

void HdRenderer::refuse_surface_() noexcept {
    close_job_();
    unfit_ = true;
    st_.state = HdOsdStatus::State::Ready;
    st_.fail = HdOsdStatus::Fail::NoSlotWindow;
    publish_();
}

void HdRenderer::close_job_() noexcept {
    driver_.abort();
    epoch_valid_ = false;
    pending_ = false;
    painter_.reset_drawn();
}

std::unique_ptr<HdRaster>& HdRenderer::raster_of_(HdTemplateId tmpl) noexcept {
    return rasters_[static_cast<std::size_t>(tmpl)];
}

std::unique_ptr<HdRaster>& HdRenderer::raster_() noexcept {
    return raster_of_(hd_layout_decl(look_.layout).tmpl);
}

bool HdRenderer::retheme_(HdLook look) noexcept {
    const HdTemplateId was = hd_layout_decl(look_.layout).tmpl;
    set_look(look);
    close_job_();
    driver_.open(theme_);
    if (!raster_open_)
        return true;
    if (hd_layout_decl(look_.layout).tmpl != was)
        raster_of_(was)->close();
    if (raster_() && raster_()->open(theme_, layout_))
        return true;
    raster_open_ = false;
    st_.state = HdOsdStatus::State::Failed;
    st_.fail = HdOsdStatus::Fail::RasterInit;
    publish_();
    return false;
}

bool HdRenderer::card_() const noexcept {
    return ask_.idle == FrontEndIdle::Awake && ask_.shows == HdOsdShows::Menu;
}

bool HdRenderer::samples_() const noexcept {
    return card_() && !paints_pattern(ask_.bg);
}

void HdRenderer::start_epoch_(const HdLayout& layout) noexcept {
    epoch_seen_ = ask_.epoch;
    epoch_valid_ = true;
    layout_ = layout;
    glass_.relayout(theme_, layout);
    painter_.reset_epoch(layout);
    canvas_.paint(frame_plane_(), ask_, theme_);
    driver_.reset_canvas();
    seq_ = {};
    if (holds_)
        holds_->new_epoch();
    shown_gen_ = {};
    pacer_.resync();
    if (raster_())
        raster_()->relayout(layout);
}

void HdRenderer::draw_() noexcept {
    if (unfit_ || !ensure_frame_())
        return;
    const HdSurface& s = ask_.surface;
    const HdLayout layout = hd_page_layout(
        hd_template_traits(hd_layout_decl(look_.layout).tmpl),
        ask_.page,
        s.size(),
        hd_game_display_of(look_)
    );
    const std::optional<PxPlane> window = frame_plane_().sub(hd_menu_box(layout));
    if (!window) {
        refuse_surface_();
        return;
    }

    const bool wallpaper = canvas_.wallpaper_edge(ask_);
    if (wallpaper)
        canvas_.load_wallpaper(ask_, w_.vfs);
    if (!epoch_valid_
        || ask_.epoch != epoch_seen_
        || layout != layout_
        || wallpaper
        || canvas_.repaint_owed(ask_))
        start_epoch_(layout);
    deadline_ = false;
    st_.fps = pacer_.fps();
    step_motion_(w_.clock.now());

    const bool card = card_();
    const bool asked = panel_asked_();
    if (panel_owed_() && card) {
        const os::RawMonotonicClock::time_point t0 = now_();
        const HdBadgeView shown = view_();
        HdDirty dirty = painter_.render(*raster_(), ask_, shown, *window);

        if (!painter_.canvas_fresh(driver_.fill_gen()) && painter_.spills(dirty, layout)) {
            start_epoch_(layout);
            dirty = painter_.render(*raster_(), ask_, shown, *window);
        }
        const os::RawMonotonicClock::time_point tr1 = now_();
        st_.render_us.note(span_us(t0, tr1));
        painter_.note_drawn(reader_.seen(), shown, driver_.fill_gen());
        const auto at = w_.clock.now();
        const HdPanelPainter::Mark mark = painter_
                                              .mark(ask_, layout, dirty, paint_frame_(true), at);
        if (mark.changed && asked && !pending_) {
            pending_ = true;
            pending_stamp_ = std::nullopt;
            if (ask_.stamp_ns != 0)
                pending_stamp_ = os::RawMonotonicClock::time_point{
                    std::chrono::nanoseconds{ask_.stamp_ns}
                };
        }
        place_(at, mark.wrote);
        const os::RawMonotonicClock::time_point t1 = now_();
        st_.panel_us.note(span_us(t0, t1));
        if (t1 - t0 >= kDeadlineNs)
            deadline_ = true;
    } else if (!card) {

        const bool fresh = painter_.canvas_fresh(driver_.fill_gen());
        bool ready = !fresh;
        if (fresh) {
            const auto at = w_.clock.now();
            const HdPanelPainter::Frame frame = paint_frame_(false);
            for (const FlipBuffer b : kFlipBuffers) {
                if (!holds_->owned(b, at))
                    continue;
                painter_.copy_rect(b, s.bounds(), frame);
                painter_.take_all(b);
                ready = true;
            }
            if (ready)
                painter_.handoff(frame);
        }
        if (ready)
            painter_.note_drawn(reader_.seen(), view_(), driver_.fill_gen());
    } else {
        place_(w_.clock.now());
    }

    const os::RawMonotonicClock::time_point t0 = now_();
    for (;;) {
        const bool sliced = slice_(now_());
        if (st_.state == HdOsdStatus::State::Failed)
            return;
        const bool flipped = flip_(w_.clock.now());
        if (!sliced && !flipped)
            break;
        if (panel_owed_() || ask_moved_() || now_() - t0 >= kSliceNs)
            break;
    }
    if (st_.state == HdOsdStatus::State::Failed)
        return;
    if (deadline_) {
        st_.state = HdOsdStatus::State::Failed;
        st_.fail = HdOsdStatus::Fail::Deadline;
    } else {
        if (st_.state != HdOsdStatus::State::Showing)
            st_.state = HdOsdStatus::State::Ready;
        st_.fail = HdOsdStatus::Fail::None;
    }
    publish_();
}

void HdRenderer::place_(HdFlipHolds::Instant at, bool wrote) noexcept {
    const HdPanelPainter::Frame frame = paint_frame_(card_());
    painter_.place(frame, at, wrote);
    if (const auto sent = holds_->last_sent(); pending_ && sent && !painter_.cards_stale(*sent))
        visible_(now_(), false);
}

bool HdRenderer::flip_(HdFlipHolds::Instant at) noexcept {
    if (!flip_wanted_() || awaits_picture_(at))
        return false;
    const auto target = flip_target_(at);
    if (!target || !holds_->owned(*target, at))
        return false;
    const FlipBuffer o = *target;
    place_(at);
    if (painter_.game_stale(o)) {
        if (driver_.job_busy())
            return false;
        driver_.begin_copy(o, painter_.game_box(o), paint_frame_(card_()), layout_);
        return driver_.job_busy();
    }
    if (painter_.cards_stale(o))
        return false;

    const HdSurface& s = ask_.surface;
    const FlipSeq next = seq_.next();
    const HdFlipSlot slot{
        .epoch = ask_.epoch,
        .seq = next,
        .view = FbView{
            .offset = o.in(s.slots.offset),
            .size = PictureSize{PicturePixels::of(s.w), PictureRows::of(s.h)},
            .stride = s.slots.stride,
            .layout = s.slots.layout
        }
    };
    if (!holds_->lend(o, at, slot))
        return false;
    picture_due_ = os::Deadline::immediate();
    seq_ = next;
    st_.state = HdOsdStatus::State::Showing;
    const os::RawMonotonicClock::time_point sent = now_();
    const CanvasGen gen = holds_->gen(o);
    if (gen != shown_gen_ && gen != driver_.fill_gen() && gen != CanvasGen{}) {
        vis_.backdrop();
        st_.bd_us.note(span_us(driver_.gen_started(), sent));
    }
    shown_gen_ = gen;
    if (pending_)
        visible_(sent, true);
    return true;
}

bool HdRenderer::slice_(os::RawMonotonicClock::time_point now) noexcept {
    switch (driver_.bands(paint_frame_(card_()), painter_)) {
        case HdBackdropDriver::Bands::Moved:
            return true;
        case HdBackdropDriver::Bands::Waiting:
            return false;
        case HdBackdropDriver::Bands::Idle:
            break;
    }
    if (!tick_due_(now))
        return false;
    pacer_.advance(now);
    ++ticks_;
    st_.skipped.set(infra::Tally{static_cast<std::uint32_t>(pacer_.missed())});

    if (!driver_.samplable() || layout_.game.is_empty() || !samples_())
        return false;
    return read_(now);
}

bool HdRenderer::read_(os::RawMonotonicClock::time_point now) noexcept {
    switch (driver_.read(now, paint_frame_(card_()), layout_)) {
        case HdBackdropDriver::ReadResult::Stuck:
            st_.fps = pacer_.fps();
            publish_();
            return false;
        case HdBackdropDriver::ReadResult::Scaling:
            return true;
        case HdBackdropDriver::ReadResult::Idle:
            return false;
    }
    return false;
}

void HdRenderer::visible_(os::RawMonotonicClock::time_point now, bool by_flip) noexcept {
    if (pending_stamp_)
        vis_.sample(span_us(*pending_stamp_, now));
    if (by_flip) {
        vis_.flipped();
    } else {
        vis_.in_place();
    }
    pending_ = false;
}

PxPlane HdRenderer::frame_plane_() noexcept {
    return PxPlane{.pixels = std::span<std::uint16_t>{frame_}, .row_px = ask_.surface.w};
}

HdPanelPainter::Frame HdRenderer::paint_frame_(bool compose) noexcept {
    return HdPanelPainter::Frame{
        .frame = frame_plane_(),
        .surface = ask_.surface,
        .glass = glass_,
        .holds = *holds_,
        .slots = *slots_,
        .compose = compose
    };
}

}
