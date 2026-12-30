// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/cec_pump.h"

#include <algorithm>
#include <cstdio>

namespace mister::app {

namespace video = svc::video;
namespace frames = svc::video::cec_frames;

void CecPump::serve(const Inputs& in, os::IKeyInjector& remote) {
    TASTY_SEAT_BODY(CecPump);
    const Instant now = clock_.now();

    if (held_key_ && now >= release_at_)
        release(remote);

    if (!in.knobs.enabled) {
        if (enabled_seen_)
            shut_down(in, remote);
        enabled_seen_ = false;
        return;
    }
    if (!enabled_seen_) {
        enabled_seen_ = true;
        gave_up_ = false;
        retry_at_ = Instant{};
    }

    if (in.apply_owed) {
        apply_seen_ = true;
        return;
    }
    if (apply_seen_) {
        apply_seen_ = false;
        drop(remote);
    }

    if (in.knobs.clock != clock_seen_) {
        clock_seen_ = in.knobs.clock;
        drop(remote);
    }
    if (!in.io || !in.hdmi_capable)
        return;
    const Io& io = *in.io;

    if (in.edid_gen != edid_gen_seen_) {
        edid_gen_seen_ = in.edid_gen;
        drop(remote);
    }
    if (!up_) {
        if (gave_up_ || now < retry_at_)
            return;
        bring_up(in, io, now, remote);
        if (!up_)
            return;
    }
    run(in, io, now, remote);
}

void CecPump::bring_up(const Inputs& in, const Io& io, Instant now, os::IKeyInjector& remote) {
    physical_ = video::cec_physical_address(in.edid);
    fallback_ = !physical_.valid();

    if (fallback_ && (claimed_ || !in.knobs.claim_at_boot)) {
        retry_at_ = now + kRetry;
        return;
    }
    const video::CecLogicalAddress la = fallback_ ? video::CecLogicalAddress::playback1()
                                                  : video::cec_logical_address(physical_);
    if (auto r = sm_.bring_up(io, in.knobs.clock.khz(), la); !r)
        return fail(r.error(), now, remote);
    if (sm_.clock_absent()) {
        gave_up_ = true;
        return;
    }
    up_ = true;
    last_error_.reset();
    const auto wire = physical_.wire();
    std::fprintf(
        stderr,
        "mister: cec: up, logical %s, physical %02X%02X%s\n",
        la.text().c_str(),
        unsigned{wire.front()},
        unsigned{wire.back()},
        fallback_ ? " (no EDID: wake only)" : ""
    );

    announce_ = fallback_ ? Announce::Done : Announce::Address;
    advertise_at_ = now;
    claim_ = in.knobs.claim_at_boot && !claimed_ ? Claim::RequestBefore : Claim::Done;
    claim_at_ = now;
    blanked_seen_ = in.blanked;
    if (in.knobs.remote_keys && !remote_open_) {
        if (auto r = remote.open(); r) {
            remote_open_ = true;
        } else {
            last_error_ = r.error();
        }
    }
}

void CecPump::run(const Inputs& in, const Io& io, Instant now, os::IKeyInjector& remote) {
    auto tx = sm_.poll_tx(io, now);
    if (!tx)
        return fail(tx.error(), now, remote);
    advertise(io, now, remote);
    if (idle()) {
        if (auto r = sm_.poll_deadline(io); !r)
            return fail(r.error(), now, remote);
        if (const auto& m = sm_.last_message())
            handle(in, io, *m, now, remote);
    }
    claim(io, now, remote);
    sleep_and_wake(in, io, now, remote);
}

void CecPump::advertise(const Io& io, Instant now, os::IKeyInjector& remote) {
    if (!idle() || announce_ == Announce::Done || now < advertise_at_)
        return;
    const video::CecRoute everyone = route_to(video::CecLogicalAddress::broadcast());
    const video::CecRoute tv = route_to(video::CecLogicalAddress::tv());
    switch (announce_) {
        case Announce::Address:
            announce_ = Announce::Name;
            send(
                io,
                frames::report_physical_address(everyone, physical_),
                video::CecRetry::Once,
                now,
                remote
            );
            break;
        case Announce::Name:
            announce_ = Announce::Source;
            send(
                io,
                frames::set_osd_name(tv, frames::kOsdName),
                video::CecRetry::Once,
                now,
                remote
            );
            break;
        case Announce::Source:
            announce_ = Announce::Done;
            send(io, frames::request_active_source(everyone), video::CecRetry::Once, now, remote);
            break;
        case Announce::Done:
            break;
    }
    advertise_at_ = now + kAdvertiseStep;
}

void CecPump::claim(const Io& io, Instant now, os::IKeyInjector& remote) {
    if (!idle() || claim_ == Claim::Done || now < claim_at_)
        return;
    const video::CecRoute everyone = route_to(video::CecLogicalAddress::broadcast());
    switch (claim_) {
        case Claim::RequestBefore:
            claim_ = Claim::WaitBefore;
            claim_at_ = now + kClaimQueryWait;
            send(io, frames::request_active_source(everyone), video::CecRetry::Once, now, remote);
            break;
        case Claim::WaitBefore:

            claim_ = active_source(false) ? Claim::Done : Claim::Image;
            if (claim_ == Claim::Done && !fallback_)
                claimed_ = true;
            break;
        case Claim::Image:
            claim_ = Claim::Active;
            claim_at_ = now + kClaimStep;
            send(
                io,
                frames::image_view_on(route_to(video::CecLogicalAddress::tv())),
                video::CecRetry::Once,
                now,
                remote
            );
            break;
        case Claim::Active:
            claim_ = Claim::Done;

            if (!fallback_) {
                claimed_ = true;
                send(
                    io,
                    frames::active_source(everyone, physical_),
                    video::CecRetry::Once,
                    now,
                    remote
                );
            }
            break;
        case Claim::Done:
            break;
    }
}

void CecPump::sleep_and_wake(
    const Inputs& in,
    const Io& io,
    Instant now,
    os::IKeyInjector& remote
) {
    if (!idle() || in.blanked == blanked_seen_)
        return;
    blanked_seen_ = in.blanked;
    if (!in.hdmi_off_enabled)
        return;

    if (!active_source(true))
        return;
    if (in.blanked && in.knobs.sleep_with_display) {
        send(
            io,
            frames::standby(route_to(video::CecLogicalAddress::broadcast())),
            video::CecRetry::Retry,
            now,
            remote
        );
    } else if (!in.blanked && in.knobs.wake_on_input) {
        claim_ = Claim::Image;
        claim_at_ = now;
    }
}

void CecPump::handle(
    const Inputs& in,
    const Io& io,
    const video::CecMessage& m,
    Instant now,
    os::IKeyInjector& remote
) {
    if (!m.length.has_opcode())
        return;
    const video::CecRoute route = m.route;
    if (!route.reaches(sm_.logical_address()))
        return;
    const std::span<const std::uint8_t> data = m.length.payload_of(m.data);
    const video::CecRoute reply = route_to(route.from);
    const video::CecRoute everyone = route_to(video::CecLogicalAddress::broadcast());
    const auto announce_if_active = [&] {
        if (active_source(true)) {
            send(
                io,
                frames::active_source(everyone, physical_),
                video::CecRetry::Retry,
                now,
                remote
            );
        }
    };
    switch (video::cec_opcode_of(m)) {
        case video::CecOpcode::GivePhysicalAddress:
            send(
                io,
                frames::report_physical_address(everyone, physical_),
                video::CecRetry::Retry,
                now,
                remote
            );
            break;
        case video::CecOpcode::GiveOsdName:
            send(
                io,
                frames::set_osd_name(reply, frames::kOsdName),
                video::CecRetry::Retry,
                now,
                remote
            );
            break;
        case video::CecOpcode::GiveDeviceVendorId:
            send(io, frames::device_vendor_id(everyone), video::CecRetry::Retry, now, remote);
            break;
        case video::CecOpcode::GetCecVersion:
            send(io, frames::cec_version(reply), video::CecRetry::Retry, now, remote);
            break;
        case video::CecOpcode::GiveDevicePowerStatus:
            send(io, frames::report_power_status(reply), video::CecRetry::Retry, now, remote);
            break;
        case video::CecOpcode::MenuRequest:
            send(io, frames::menu_status(reply), video::CecRetry::Retry, now, remote);
            break;
        case video::CecOpcode::RequestActiveSource:
            announce_if_active();
            break;
        case video::CecOpcode::ActiveSource:
            if (const auto source = video::CecPhysicalAddress::of(data))
                active_ = *source;
            break;
        case video::CecOpcode::RoutingChange: {

            const auto past_old = data.subspan(
                std::min(data.size(), sizeof(video::CecPhysicalAddress))
            );
            if (const auto to = video::CecPhysicalAddress::of(past_old)) {
                active_ = *to;
                announce_if_active();
            }
            break;
        }
        case video::CecOpcode::SetStreamPath:
            if (const auto path = video::CecPhysicalAddress::of(data)) {
                active_ = *path;
                announce_if_active();
            }
            break;
        case video::CecOpcode::UserControlPressed:
            if (data.empty())
                break;
            if (const auto choice = video::cec_key_of(video::cec_user_control_of(data[0])))
                press(in, *choice, now, remote);
            break;
        case video::CecOpcode::UserControlReleased:
            if (in.knobs.remote_keys)
                release(remote);
            break;

        case video::CecOpcode::ImageViewOn:
        case video::CecOpcode::Standby:
        case video::CecOpcode::SetOsdName:
        case video::CecOpcode::ReportPhysicalAddress:
        case video::CecOpcode::DeviceVendorId:
        case video::CecOpcode::MenuStatus:
        case video::CecOpcode::ReportPowerStatus:
        case video::CecOpcode::CecVersion:
            break;
    }
}

void CecPump::press(
    const Inputs& in,
    const video::CecKeyChoice& choice,
    Instant now,
    os::IKeyInjector& remote
) {
    if (!in.knobs.remote_keys)
        return;
    const std::optional<svc::EvdevCode> key = choice.pick(in.menu_present);
    if (!key)
        return;
    if (!remote_open_) {
        if (auto r = remote.open(); !r) {
            last_error_ = r.error();
            return;
        }
        remote_open_ = true;
    }
    if (held_key_ && *held_key_ != *key)
        release(remote);
    if (!held_key_) {
        key->inject_into(remote, true);
        held_key_ = key;
    }
    release_at_ = now + kKeyHold;
}

void CecPump::release(os::IKeyInjector& remote) noexcept {
    if (!held_key_)
        return;
    held_key_->inject_into(remote, false);
    held_key_.reset();
}

void CecPump::shut_down(const Inputs& in, os::IKeyInjector& remote) noexcept {
    release(remote);
    if (up_ && in.io) {
        if (auto r = sm_.shut_down(*in.io); !r)
            last_error_ = r.error();
    }
    drop(remote);
}

void CecPump::send(
    const Io& io,
    const video::CecMessage& m,
    video::CecRetry retry,
    Instant now,
    os::IKeyInjector& remote
) {
    if (auto r = sm_.transmit(io, m, retry, now); !r)
        fail(r.error(), now, remote);
}

void CecPump::fail(const Error& e, Instant now, os::IKeyInjector& remote) noexcept {
    last_error_ = e;
    drop(remote);
    retry_at_ = now + kRetry;
}

void CecPump::drop(os::IKeyInjector& remote) noexcept {
    release(remote);
    up_ = false;
    announce_ = Announce::Done;
    claim_ = Claim::Done;
}

bool CecPump::active_source(bool assume_when_unknown) const noexcept {
    if (!active_.valid())
        return assume_when_unknown;
    return active_ == physical_;
}

video::CecRoute CecPump::route_to(video::CecLogicalAddress dest) const noexcept {
    return video::CecRoute{sm_.logical_address(), dest};
}

}
