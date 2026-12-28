// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/osd_wire.h"

#include "infra/prelude.h"
#include "proto/link/spi_frame.h"

namespace mister::app {

Ex<void> OsdWire::show_as(
    hal::ISpiTransport& link,
    proto::LinkOp::OsdShow s,
    ShowOwner owner,
    proto::OsdTarget t
) noexcept {
    proto::link::SpiFrame own{link};
    proto::ILinkFrame& frame = control_frame_(own);

    asleep_ = false;
    const bool drop_hdmi = proto::includes_hdmi(target_) && !proto::includes_hdmi(t);
    if (drop_hdmi) {
        if (auto e = osd_.set_target(proto::OsdTarget::Hdmi); !e)
            return e;
        if (auto e = osd_.set_visible(frame, false); !e)
            return e;
    }
    if (auto e = osd_.set_target(t); !e)
        return e;
    switch (s) {
        case proto::LinkOp::OsdShow::Off:
            if (auto r = osd_.set_visible(frame, false); !r)
                return r;
            latch_lit(s, owner, t);
            return {};
        case proto::LinkOp::OsdShow::Menu:
            if (auto r = osd_.set_visible(frame, true); !r)
                return r;
            latch_lit(s, owner, t);
            return {};
        case proto::LinkOp::OsdShow::Overlay: {

            if (owner == ShowOwner::Policy) {
                std::optional<proto::InfoWindow> window = info_seen_.take_if_changed(
                    surface_->info_window_cell()
                );
                if (!window) {
                    const auto sampled = surface_->info_window_cell().sample();
                    if (sampled)
                        window = sampled.value;
                }
                if (window && !window->empty()) {
                    if (auto r = osd_.enable_info(frame, *window); !r) {
                        info_failures_.add();
                        info_seen_.forget();
                        return r;
                    }
                    info_writes_.add();
                    latch_lit(s, owner, t);
                    return {};
                }
            }
            if (auto r = osd_.enable(frame, proto::link::OsdMode::Message); !r)
                return r;
            latch_lit(s, owner, t);
            return {};
        }
    }

    return std::unexpected(Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(s)});
}

Ex<void> OsdWire::rotate_(
    hal::ISpiTransport& link,
    proto::OsdTarget target,
    proto::OsdRotation rotation
) noexcept {
    if (auto aimed = osd_.set_target(target); !aimed)
        return aimed;
    proto::link::SpiFrame frame{link};
    return osd_.set_rotation(frame, rotation);
}

Ex<void> OsdWire::send_rotation(hal::ISpiTransport& link) noexcept {
    const proto::OsdTarget latched = target_;
    Ex<void> sent{};
    if (rotations_.hdmi == rotations_.vga) {
        sent = rotate_(link, proto::OsdTarget::All, rotations_.hdmi);
    } else {
        sent = rotate_(link, proto::OsdTarget::Hdmi, rotations_.hdmi);
        if (sent)
            sent = rotate_(link, proto::OsdTarget::Vga, rotations_.vga);
    }
    const Ex<void> restored = osd_.set_target(latched);
    if (!sent) {
        tally_.rotation_failures.add();
        return sent;
    }
    if (!restored) {
        tally_.rotation_failures.add();
        return restored;
    }
    tally_.rotations_sent.add();
    return {};
}

Ex<void> OsdWire::release(hal::ISpiTransport& link, ShowOwner owner) noexcept {
    if (!opened_by(owner))
        return {};
    opener_.reset();
    return show_as(link, proto::LinkOp::OsdShow::Off, ShowOwner::Policy, target_);
}

Ex<void> OsdWire::reassert_show(hal::ISpiTransport& link) noexcept {

    if (!reasserted_ && !asleep_ && lit()) {

        if (auto r = show_as(link, show_, ShowOwner::Policy, target_); !r)
            return r;
    }
    reasserted_ = true;
    return {};
}

Ex<void> OsdWire::menu_ctl(hal::ISpiTransport& link, bool enable) noexcept {
    proto::link::SpiFrame own{link};
    proto::ILinkFrame& frame = control_frame_(own);
    if (auto e = osd_.set_target(target_); !e)
        return e;
    if (auto e = osd_.menu_ctl(frame, enable); !e)
        return e;
    asleep_ = !enable;
    tally_.menu_ctls_sent.add();
    return {};
}

bool OsdWire::emit_info_window_(hal::ISpiTransport& link) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(OsdWire, B);
    const std::optional<proto::InfoWindow> w = info_seen_.take_if_changed(
        surface_->info_window_cell()
    );
    if (!w)
        return false;
    if (w->empty()) {

        if (!lit())
            return false;
        if (auto r = show_as(link, show_, ShowOwner::Policy, target_); !r) {
            info_failures_.add();
            info_seen_.forget();
            return true;
        }
        return true;
    }
    proto::link::SpiFrame frame{link};
    if (auto sent = osd_.enable_info(frame, *w); !sent) {
        info_failures_.add();
        info_seen_.forget();
        return true;
    }
    info_writes_.add();
    return true;
}

}
