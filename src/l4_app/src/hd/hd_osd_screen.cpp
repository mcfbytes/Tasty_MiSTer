// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hd/hd_osd_screen.h"

#include <chrono>
#include <cstdio>

#include "app/hd/hd_flip_holds.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/hps_framebuffer.h"
#include "hal/fb_scanout_caps.h"

namespace mister::app::hd {
namespace {

constexpr std::chrono::nanoseconds kCurtain = HdFlipHolds::kLatch;

}

void HdOsdScreen::publish_ask_(bool is_open) noexcept {
    HdOsdAsk ask{};
    ask.open = is_open;
    ask.epoch = epoch_;
    ask.look = standing_.look;
    ask.bg = standing_.bg;
    ask.idle = standing_.idle;
    ask.ini_name = standing_.ini_name;
    ask.knobs = standing_.knobs;
    standing_sent_ = standing_;
    if (is_open) {
        ask.shows = open_.shows;
        ask.surface = surface_;
        ask.video_applies = applies_seen_;
        ask.page = open_.page;
        ask.badge = open_.badge;
        ask.slots = open_.slots;
        open_sent_ = open_;
    }
    const std::int64_t ns = os::since_boot(w_.clock.now()).count();
    ask.stamp_ns = ns < 0 ? 0 : static_cast<std::uint64_t>(ns);
    w_.ask.publish(ask);
    w_.wake.flag().kick_if_armed();
}

void HdOsdScreen::retry_drop_() noexcept {
    if (!drop_owed_)
        return;
    if (!owns_()) {

        drop_owed_ = false;
        shown_.reset();
        sync_console_();
        return;
    }
    if (!w_.fb.drop(*lease_))
        return;
    drop_owed_ = false;
    shown_.reset();
    sync_console_();
}

void HdOsdScreen::close_() noexcept {
    if (phase_ != Phase::Closed)
        publish_ask_(false);
    phase_ = Phase::Closed;
    reveal_at_.reset();
    open_.badge = HdOsdStatus::Badge::Unknown;
    open_.slots = {};
    reraise_owed_ = false;
    owed_.reset();
    if (!owns_()) {
        drop_owed_ = false;
        shown_.reset();
    } else if (w_.fb.drop(*lease_)) {
        drop_owed_ = false;
        shown_.reset();
    } else {
        drop_owed_ = true;
    }
    while (w_.flips.take()) {
    }
    sync_console_();
}

void HdOsdScreen::sync_console_() noexcept {
    if (owns_()) {
        capture_console_();
    } else {
        release_console_();
    }
    if (phase_ == Phase::Closed && !guarded_vt_)
        show_cursor_();
}

void HdOsdScreen::hide_cursor_() noexcept {
    if (!w_.vt || hushed_vt_)
        return;
    const auto vt = w_.vt->active();
    if (!vt)
        return;
    const auto mode = w_.vt->text_mode(*vt);
    if (!mode || !*mode)
        return;
    w_.vt->cursor(*vt, false);
    hushed_vt_ = *vt;
}

void HdOsdScreen::show_cursor_() noexcept {
    if (!hushed_vt_)
        return;
    if (w_.vt && w_.cursor == ConsoleCursor::Restored)
        w_.vt->cursor(*hushed_vt_, true);
    hushed_vt_.reset();
}

void HdOsdScreen::capture_console_() noexcept {
    if (!w_.vt || guarded_vt_)
        return;
    const auto vt = w_.vt->active();
    if (!vt)
        return;
    const auto mode = w_.vt->text_mode(*vt);
    if (!mode || !*mode)
        return;
    w_.vt->graphics(*vt);
    guarded_vt_ = *vt;
    if (!hushed_vt_)
        hushed_vt_ = *vt;
}

void HdOsdScreen::release_console_() noexcept {
    if (!guarded_vt_)
        return;
    if (w_.vt)
        w_.vt->text(*guarded_vt_);
    guarded_vt_.reset();
}

bool HdOsdScreen::try_open_() noexcept {
    const OutputSize out = w_.output.output_size();
    const auto fit = fit_surface(w_.fb.region_bytes(), out, w_.fb.scanout_caps(), under_);
    if (!fit)
        return false;
    surface_ = *fit;
    out_ = out;
    std::fprintf(
        stderr,
        "mister: HD: the surface opens for the %s: %ux%u\n",
        under_ == HdUnder::Core ? "core" : "front end",
        surface_.w,
        surface_.h
    );
    applies_seen_ = w_.stats.sample().value.applies;
    epoch_ = epoch_.next();
    phase_ = Phase::Intends;
    hide_cursor_();
    publish_ask_(true);
    return true;
}

bool HdOsdScreen::raise_(const FbView& view) noexcept {

    const bool fresh = !w_.fb.raised() || curtain_due_;
    const bool first = fresh && w_.fb.scanout_caps().geometry == hal::GeometryLatch::Live;
    const bool dark = first || reveal_at_.has_value();
    const auto raised = w_.fb.raise_view(
        FbTenant::HdOsd,
        view,
        dark ? FbReveal::Held : FbReveal::AtOnce
    );
    if (!raised)
        return false;
    lease_ = *raised;
    curtain_due_ = false;
    if (first)
        reveal_at_ = os::Deadline::in(w_.clock, kCurtain);
    return true;
}

void HdOsdScreen::on_core_switch() noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    curtain_due_ = true;
}

void HdOsdScreen::serve_reveal_() noexcept {
    if (!reveal_at_)
        return;
    if (!owns_()) {
        reveal_at_.reset();
        return;
    }
    if (!reveal_at_->expired(w_.clock))
        return;
    if (w_.fb.reveal(*lease_))
        reveal_at_.reset();
}

bool HdOsdScreen::reraise_() noexcept {
    if (!shown_)
        return false;
    const bool raised = raise_((*shown_)->view);
    sync_console_();
    if (!raised)
        return false;
    phase_ = Phase::Covers;
    return true;
}

void HdOsdScreen::on_applies_() noexcept {
    const infra::Tally applies = w_.stats.sample().value.applies;
    if (applies == applies_seen_)
        return;
    const OutputSize out = w_.output.output_size();
    const bool sized = !(out == out_);
    phase_ = Phase::Open;
    applies_seen_ = applies;
    if (!sized) {
        publish_ask_(true);
        if (shown_)
            reraise_owed_ = !reraise_();
        return;
    }
    out_ = out;
    refit_();
}

void HdOsdScreen::refit_() noexcept {
    const auto fit = fit_surface(w_.fb.region_bytes(), out_, w_.fb.scanout_caps(), under_);
    if (!fit) {
        close_();
        return;
    }
    surface_ = *fit;
    curtain_due_ = true;
    epoch_ = epoch_.next();
    shown_.reset();
    owed_.reset();
    reraise_owed_ = false;
    publish_ask_(true);
}

void HdOsdScreen::raise_job_(HdFlipChannel::Job job) noexcept {
    reraise_owed_ = false;
    if (w_.fb.held()) {
        owed_ = std::move(job);
        return;
    }
    if (!raise_(job->view)) {
        owed_ = std::move(job);
        sync_console_();
        return;
    }
    drop_owed_ = false;
    phase_ = Phase::Covers;
    shown_ = std::move(job);
    sync_console_();
}

void HdOsdScreen::take_jobs_() noexcept {
    if (owed_) {
        auto job = std::move(*owed_);
        owed_.reset();
        if (!job || job->epoch != epoch_) {
            if (job)
                stale_drops_.add();
        } else {
            raise_job_(std::move(job));
        }
    }
    for (;;) {
        auto job = w_.flips.take();
        if (!job)
            break;
        if (job->epoch != epoch_) {
            stale_drops_.add();
            continue;
        }
        raise_job_(std::move(job));
    }
}

void HdOsdScreen::tick(
    infra::OptRef<const PageDescription> page,
    HdOsdStatus::Badge badge,
    HdStatusSlots slots,
    HdLook look,
    FrontEndBg bg,
    FrontEndIdle idle,
    std::string_view ini_name,
    HdUnder under
) noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    const bool under_changed = under != under_;
    under_ = under;
    standing_.look = look;
    standing_.bg = bg;
    standing_.idle = idle;
    standing_.ini_name = svc::ini_file_name(ini_name);
    retry_drop_();
    (void)status_seen_.take_if_changed(w_.status, status_);

    const bool unfit = hd_fail_row(status_.fail).sort == HdFailClass::DoesNotFit;
    if (unfit && phase_ != Phase::Closed)
        refusal_ = surface_ask_();
    if (refusal_ && !(*refusal_ == surface_ask_()))
        refusal_.reset();
    const bool live = status_.state == HdOsdStatus::State::Ready
        || status_.state == HdOsdStatus::State::Showing;

    if (!live || (!page && !paints_pattern(bg))) {
        close_();
        return;
    }
    open_ = Open{
        .shows = page ? HdOsdShows::Menu : HdOsdShows::Background,
        .page = page ? *page : PageDescription{},
        .badge = badge,
        .slots = slots
    };

    if (phase_ != Phase::Closed && (w_.fb.held() || w_.fb.shows_console())) {
        close_();
        return;
    }

    if (under_changed && phase_ != Phase::Closed) {
        const auto fit = fit_surface(w_.fb.region_bytes(), out_, w_.fb.scanout_caps(), under_);
        if (!fit || fit->w != surface_.w || fit->h != surface_.h) {
            phase_ = Phase::Open;
            refit_();
            std::fprintf(
                stderr,
                "mister: HD: the surface refits for the %s: %ux%u\n",
                under_ == HdUnder::Core ? "core" : "front end",
                surface_.w,
                surface_.h
            );
        }
    }
    if (phase_ != Phase::Closed)
        on_applies_();
    if (phase_ == Phase::Closed) {
        if (available() && !unfit && !refused_())
            (void)try_open_();
    } else if (open_ != open_sent_ || standing_ != standing_sent_) {
        publish_ask_(true);
    }
    if (phase_ != Phase::Closed) {
        serve_reveal_();
        take_jobs_();
    }
    if (reraise_owed_)
        reraise_owed_ = !reraise_();
}

void HdOsdScreen::set_render_knobs(HdRenderKnobs knobs) noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    standing_.knobs = knobs;
}

bool HdOsdScreen::owns_() const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    return lease_ && w_.fb.holds(*lease_);
}

bool HdOsdScreen::intends_hdmi() const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    return phase_ >= Phase::Intends && open_.shows == HdOsdShows::Menu;
}

bool HdOsdScreen::covers_hdmi() const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    return phase_ == Phase::Covers;
}

void HdOsdScreen::release_console() noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    release_console_();
    show_cursor_();
}

bool HdOsdScreen::tenant_holds_() const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    return w_.fb.held() || (w_.fb.raised() && !owns_());
}

bool HdOsdScreen::available() const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    if (status_.state != HdOsdStatus::State::Ready && status_.state != HdOsdStatus::State::Showing)
        return false;
    return !tenant_holds_();
}

HdOsdScreen::SurfaceAsk HdOsdScreen::surface_ask_() const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    const OutputSize out = phase_ == Phase::Closed ? w_.output.output_size() : out_;
    return SurfaceAsk{.out = out, .under = under_, .look = standing_.look};
}

bool HdOsdScreen::refused_() const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    return refusal_ && *refusal_ == surface_ask_();
}

HdPresence HdOsdScreen::presence(const HdPresenceFacts& facts) const noexcept {
    TASTY_SEAT_BODY(HdOsdScreen);
    if (!facts.style_on)
        return HdPresence::absent(HdAbsence::StyleOff);
    if (facts.direct_video)
        return HdPresence::absent(HdAbsence::DirectVideo);
    if (facts.sink_detached)
        return HdPresence::absent(HdAbsence::NoSink);
    if (tenant_holds_())
        return HdPresence::absent(HdAbsence::Tenant);
    const OutputSize out = surface_ask_().out;
    if (out.empty())
        return HdPresence::absent(HdAbsence::NoMode);
    if (!fit_surface(w_.fb.region_bytes(), out, w_.fb.scanout_caps(), under_))
        return HdPresence::absent(HdAbsence::DoesNotFit);
    if (const auto fault = hd_renderer_fault(status_))
        return HdPresence::faulted(*fault);
    if (hd_fail_row(status_.fail).sort == HdFailClass::DoesNotFit || refused_())
        return HdPresence::absent(HdAbsence::DoesNotFit);
    switch (status_.state) {
        case HdOsdStatus::State::Ready:
        case HdOsdStatus::State::Showing:
            return HdPresence::present();
        case HdOsdStatus::State::Off:
        case HdOsdStatus::State::Failed:
            break;
    }
    return HdPresence::pending();
}

}
