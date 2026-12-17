// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/adv7513_seat.h"

#include <utility>

#include "app/video_wire.h"
#include "infra/prelude.h"
#include "svc/video/hdmi_link.h"
#include "svc/video/video_sample.h"
#include "infra/tally.h"

namespace mister::app {

Adv7513Seat::Adv7513Seat(
    const os::IClock& clock,
    const hal::VideoOutDecl& board,
    infra::OptRef<svc::video::adv7513::II2cAdapter> i2c,
    const hal::IHdmiInterrupt& hdmi_int
) noexcept
    : clock_(clock),
      board_(board),
      hdmi_int_(hdmi_int),
      adapter_(i2c ? *i2c : i2c_backend_),
      breaker_(adapter_),
      main_map_(breaker_, svc::video::adv7513::kMainAddr),
      edid_map_(breaker_, svc::video::adv7513::kEdidAddr),
      cec_map_(breaker_, svc::video::adv7513::kCecAddr) {}

bool Adv7513Seat::hdmi_int_asserted() const {
    TASTY_SEAT_BODY(Adv7513Seat);
    return hdmi_int_.hdmi_int_asserted();
}

svc::video::adv7513::Io Adv7513Seat::io() noexcept {
    svc::video::adv7513::Io io{};
    io.main = infra::OptRef<svc::video::adv7513::IRegMap>{main_map_};
    io.edid = infra::OptRef<svc::video::adv7513::IRegMap>{edid_map_};
    io.cec = infra::OptRef<svc::video::adv7513::IRegMap>{cec_map_};
    io.hdmi = infra::OptRef<const hal::IHdmiInterrupt>{*this};
    io.delay = infra::OptRef<os::IDelay>{delay_};
    io.clock = infra::OptRef<const os::IClock>{clock_};
    return io;
}

void Adv7513Seat::on_core_loaded(Host h) {
    init_pending_ = true;
    ints_armed_ = false;
    prelude_done_seen_ = h.answers.completions;
    h.hdmi.set_hdmi_capable(false);
    hpd_gen_seen_ = h.hdmi.hotplug_generation();
    audio_gen_seen_ = h.hdmi.audio_generation();
}

Adv7513Seat::Out Adv7513Seat::hotplug(Host h, const svc::video::adv7513::InitOptions& init) {
    Out out{};
    if (!adv_)
        return out;

    if (!ints_armed_) {
        if (h.answers.completions == prelude_done_seen_)
            return out;
        ints_armed_ = true;
        const bool has_int = h.answers.hdmi_int.nonzero();
        h.hdmi.set_hdmi_capable(has_int);
        if (has_int) {
            if (auto r = adv_->arm_interrupts(true); !r)
                out.error = r.error();

            if (auto r = h.hdmi.sample_sink(*adv_); !r)
                out.error = r.error();
        }
    }
    if (!h.hdmi.hdmi_capable())
        return out;

    const os::RawMonotonicClock::time_point now = clock_.now();
    if (now < next_hpd_)
        return out;
    next_hpd_ = now + std::chrono::milliseconds{100};
    const std::uint32_t failed_before = breaker_.failures();
    if (auto r = h.hdmi.poll_hotplug(*adv_); !r)
        out.error = r.error();
    bus_.poll_errors.add(infra::Tally{breaker_.failures() - failed_before});

    if (const auto g = h.hdmi.hotplug_generation(); g != hpd_gen_seen_) {
        hpd_gen_seen_ = g;
        init_pending_ = true;
        out.edge = Edge::Owed;
    }
    if (const auto g = h.hdmi.audio_generation(); g != audio_gen_seen_) {
        audio_gen_seen_ = g;
        if (auto r = adv_->configure_audio(init); !r) {
            out.error = r.error();
        }
    }
    return out;
}

Adv7513Seat::Out Adv7513Seat::configure(
    Host h,
    const svc::video::adv7513::InitOptions& init,
    const Spd& spd,
    const svc::video::VideoSample& sample
) {
    Out out{};
    if (!probed_) {
        probed_ = true;
        if (!attach(out))
            return out;
    }
    const bool want_init = init_pending_;
    init_pending_ = false;

    if (want_init)
        h.hdmi.clear_init_owed();

    if (!adv_)
        return out;

    if (!want_init)
        return out;

    svc::video::adv7513::InitOptions opts = init;
    opts.has_hdmi_int = h.hdmi.hdmi_capable();
    const auto r = adv_->configure(opts);
    if (!r) {
        out.error = r.error();
        init_ok_ = false;
        out.outcome = VideoI2cOutcome::Failed;
        out.edge = Edge::Lost;
        return out;
    }
    init_ok_ = true;
    out.outcome = VideoI2cOutcome::Configured;

    picture_sent_.reset();
    vrr_sent_.reset();

    send_spd(out, spd, sample);
    return out;
}

bool Adv7513Seat::attach(Out& out) {
    breaker_.reset();
    auto o = svc::video::adv7513::Adv7513Bus::attach(breaker_, board_);
    probe_ = std::move(o.report);
    if (probe_.presence == svc::video::adv7513::Presence::FabricOwned) {

        fabric_owned_ = true;
        out.outcome = VideoI2cOutcome::Unwired;
        breaker_.hold();
        return false;
    }
    if (!o.bus) {
        out.error = o.bus.error();
        out.outcome = probe_.presence == svc::video::adv7513::Presence::Ambiguous
            ? VideoI2cOutcome::Ambiguous
            : VideoI2cOutcome::Absent;

        breaker_.hold();
        schedule_reprobe();
        return false;
    }
    adv_.emplace(std::move(*o.bus));
    out.outcome = VideoI2cOutcome::Present;
    attached_ = clock_.now();
    return true;
}

void Adv7513Seat::schedule_reprobe() noexcept {
    next_probe_ = clock_.now() + probe_backoff_ms_;
    probe_backoff_ms_ = probe_backoff_ms_ >= kReprobeMaxMs / 2 ? kReprobeMaxMs
                                                               : probe_backoff_ms_ * 2;
}

Adv7513Seat::Out Adv7513Seat::recover() {
    Out out{};
    if (!probed_ || fabric_owned_)
        return out;
    if (adv_) {
        if (!breaker_.tripped())
            return out;
        observe_bus();
        writes_base_ = bus_.writes;
        errors_base_ = bus_.errors;
        adv_.reset();
        init_ok_ = false;
        out.outcome = VideoI2cOutcome::Failed;

        if (clock_.now() - attached_ >= kReprobeMaxMs)
            probe_backoff_ms_ = kReprobeFirstMs;
        schedule_reprobe();
        out.edge = Edge::Lost;
        return out;
    }
    if (clock_.now() < next_probe_)
        return out;
    bus_.reprobes.add();
    if (!attach(out))
        return out;
    init_pending_ = true;
    out.edge = Edge::Owed;
    return out;
}

void Adv7513Seat::observe_bus() noexcept {
    bus_ = fold_bus();
}

Adv7513Seat::BusReport Adv7513Seat::fold_bus() const noexcept {
    BusReport r = bus_;
    if (adv_) {
        r.writes = writes_base_.sum(infra::Tally{adv_->writes()});
        r.errors = errors_base_.sum(infra::Tally{adv_->errors()});
        if (!r.fail_reg)
            r.fail_reg = adv_->fail_reg();
        if (!r.spd_fail_reg)
            r.spd_fail_reg = adv_->spd_fail_reg();
    }
    return r;
}

Adv7513Seat::BusReport Adv7513Seat::report() const noexcept {
    BusReport r = fold_bus();
    r.first = breaker_.first();
    r.last_errno = breaker_.last_errno();
    r.trips = infra::Tally{breaker_.trips()};
    r.breaker_open = breaker_.tripped();
    return r;
}

void Adv7513Seat::apply(const BusReport& r, VideoPumpStats& stats) noexcept {
    stats.i2c_writes = r.writes;
    stats.i2c_errors = r.errors;
    stats.i2c_fail_reg = r.fail_reg;
    stats.spd_fail_reg = r.spd_fail_reg;
    if (r.first) {
        stats.i2c_first_op = r.first->op_byte();
        stats.i2c_first_reg = r.first->reg;
        stats.i2c_first_errno = r.first->err;
    }
    stats.i2c_last_errno = r.last_errno;
    stats.i2c_trips = r.trips;
    stats.i2c_breaker_open = r.breaker_open;
    stats.i2c_verify_errors = r.verify_errors;
    stats.i2c_poll_errors = r.poll_errors;
    stats.i2c_reprobes = r.reprobes;
    stats.spd_sends = r.spd_sends;
    stats.spd_disables = r.spd_disables;
    stats.spd_dv1_sends = r.spd_dv1_sends;
    stats.spd_dv1_nowidth = r.spd_dv1_nowidth;
    stats.spd_noname = r.spd_noname;
}

Adv7513Seat::Out Adv7513Seat::update_spd(const Spd& spd, const svc::video::VideoSample& sample) {
    Out out{};
    send_spd(out, spd, sample);
    return out;
}

void Adv7513Seat::send_spd(Out& out, const Spd& spd, const svc::video::VideoSample& sample) {
    if (!adv_)
        return;
    if (spd.form == svc::video::SpdForm::None)
        return;
    if (freesync_live())
        return;

    Ex<void> r{};
    if (!probe_.spd_ack()) {
        r = adv_->spd_disable();
        if (r)
            bus_.spd_disables.add();
    } else if (spd.form == svc::video::SpdForm::Standard) {
        if (spd.name.empty())
            bus_.spd_noname.add();
        const auto core = svc::CoreSlug::of(spd.name);
        if (!core) {
            out.error = Error{Errc::bad_format, ERR_SITE(), 0};
            return;
        }
        r = adv_->spd_config(svc::video::adv7513::build_standard_spd(*core));
        if (r)
            bus_.spd_sends.add();
    } else {

        if (sample.active.width == 0) {
            bus_.spd_dv1_nowidth.add();
            return;
        }
        if (spd.name.empty())
            bus_.spd_noname.add();
        const svc::video::Dv1Facts facts{
            .sample = sample,
            .menu = spd.form == svc::video::SpdForm::Dv1Menu && spd.menu_present,
            .dir = spd.dir
        };
        r = adv_->spd_config(svc::video::build_dv1_spd(facts, spd.name));
        if (r)
            bus_.spd_dv1_sends.add();
    }

    if (!r) {

        out.error = r.error();
    }
}

Adv7513Seat::ModeOut Adv7513Seat::program_mode(const svc::video::Modeline& m) {
    ModeOut out{};
    if (!adv_)
        return out;
    auto r = adv_->set_mode(m, false);
    if (!r) {
        out.error = r.error();
        out.outcome = VideoI2cOutcome::Failed;
        return out;
    }
    const std::uint32_t failed_before = breaker_.failures();
    auto v = adv_->verify(m, false);
    bus_.verify_errors.add(infra::Tally{breaker_.failures() - failed_before});
    if (!v) {
        out.error = v.error();
        out.outcome = VideoI2cOutcome::Failed;
        return out;
    }
    out.outcome = v->matched ? VideoI2cOutcome::Verified : VideoI2cOutcome::Configured;
    return out;
}

}
