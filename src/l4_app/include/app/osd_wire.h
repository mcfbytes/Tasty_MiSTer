// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/carrier.h"
#include "app/spi_osd_rows.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "hal/spi_transport.h"
#include "infra/prelude.h"
#include "proto/link_op.h"
#include "proto/link/frame_route.h"
#include "proto/link/osd_transport.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"

namespace mister::app {

class OsdWire {
    TASTY_SEAT_MEDIATOR(Ui, RT);

public:
    explicit OsdWire(proto::OsdSurface& surface) noexcept
        : surface_(&surface),
          link_rows_(surface, tally_),
          status_rows_(surface, tally_) {}

    OsdWire(const OsdWire&) = delete;
    OsdWire& operator=(const OsdWire&) = delete;

    bool flush_one(hal::ISpiTransport& link) noexcept {
        if (emit_info_window_(link))
            return true;
        return link_carries(route_) ? link_rows_.flush_one(link) : status_rows_.flush_one(link);
    }

    void bind_rows(Carrier r) noexcept { route_ = r; }

    [[nodiscard]] Carrier page_route() const noexcept { return route_; }

    void bind_frames(infra::OptRef<proto::link::FrameRoute> frames) noexcept { frames_ = frames; }

    void bind_rotations(proto::OsdRotations rotations) noexcept { rotations_ = rotations; }

    [[nodiscard]] Ex<void> send_rotation(hal::ISpiTransport& link) noexcept;

    enum class ShowOwner : std::uint8_t { Policy, Bar };

    [[nodiscard]] Ex<void> set_show(hal::ISpiTransport& link, proto::LinkOp::OsdShow s) noexcept {
        return set_show(link, s, target_);
    }

    [[nodiscard]] Ex<void> set_show(
        hal::ISpiTransport& link,
        proto::LinkOp::OsdShow s,
        proto::OsdTarget t
    ) noexcept {
        return show_as(link, s, ShowOwner::Policy, t);
    }

    [[nodiscard]] Ex<void> show_as(
        hal::ISpiTransport& link,
        proto::LinkOp::OsdShow s,
        ShowOwner owner
    ) noexcept {
        return show_as(link, s, owner, target_);
    }

    [[nodiscard]] Ex<void> show_as(
        hal::ISpiTransport& link,
        proto::LinkOp::OsdShow s,
        ShowOwner owner,
        proto::OsdTarget t
    ) noexcept;

    [[nodiscard]] Ex<void> release(hal::ISpiTransport& link, ShowOwner owner) noexcept;

    [[nodiscard]] bool opened_by(ShowOwner owner) const noexcept { return opener_ == owner; }

    [[nodiscard]] Ex<void> reassert_show(hal::ISpiTransport& link) noexcept;

    void on_fabric_reprogrammed() noexcept {
        show_ = proto::LinkOp::OsdShow::Off;
        opener_.reset();
        reasserted_ = false;
        asleep_ = false;
    }

    [[nodiscard]] Ex<void> set_visible(hal::ISpiTransport& link, bool on) noexcept {
        return set_show(link, on ? proto::LinkOp::OsdShow::Menu : proto::LinkOp::OsdShow::Off);
    }

    [[nodiscard]] Ex<void> menu_ctl(hal::ISpiTransport& link, bool enable) noexcept;

    infra::Tally rows_flushed() const noexcept { return tally_.rows_flushed; }

    infra::Tally flush_failures() const noexcept { return tally_.flush_failures; }

    infra::Tally commits_refused() const noexcept { return tally_.commits_refused; }

    infra::Tally sample_refusals() const noexcept { return tally_.sample_refusals; }

    infra::Tally starved() const noexcept { return tally_.starved; }

    std::uint32_t backlog_high_water() const noexcept { return tally_.backlog_hw; }

    infra::Tally page_rows_sent() const noexcept { return tally_.page_rows_sent; }

    infra::Tally status_rows_sent() const noexcept { return tally_.status_rows_sent; }

    infra::Tally visibility_writes() const noexcept { return vis_writes_; }

    infra::Tally menu_ctls_sent() const noexcept { return tally_.menu_ctls_sent; }

    bool asleep() const noexcept { return asleep_; }

    infra::Tally info_window_writes() const noexcept { return info_writes_; }

    infra::Tally info_window_failures() const noexcept { return info_failures_; }

    infra::Tally rotations_sent() const noexcept { return tally_.rotations_sent; }

    infra::Tally rotation_failures() const noexcept { return tally_.rotation_failures; }

    proto::LinkOp::OsdShow show() const noexcept { return show_; }

    bool lit() const noexcept { return show_ != proto::LinkOp::OsdShow::Off; }

    bool has_focus() const noexcept { return show_ == proto::LinkOp::OsdShow::Menu; }

    proto::OsdRowCount backlog() const noexcept {
        return link_carries(route_) ? link_rows_.backlog() : status_rows_.backlog();
    }

    proto::OsdSurface& surface() noexcept { return *surface_; }

private:
    bool emit_info_window_(hal::ISpiTransport& link) noexcept;

    [[nodiscard]] Ex<void> rotate_(
        hal::ISpiTransport& link,
        proto::OsdTarget target,
        proto::OsdRotation rotation
    ) noexcept;

    [[nodiscard]] proto::ILinkFrame& control_frame_(proto::ILinkFrame& own) noexcept {
        return frames_ ? frames_->frame(own) : own;
    }

    void latch_lit(proto::LinkOp::OsdShow s, ShowOwner owner, proto::OsdTarget t) noexcept {
        show_ = s;
        target_ = t;
        if (s == proto::LinkOp::OsdShow::Menu) {
            opener_.reset();
        } else if (owner == ShowOwner::Bar && s != proto::LinkOp::OsdShow::Off) {
            opener_ = owner;
        }
        vis_writes_.add();
    }

    proto::OsdSurface* surface_;
    OsdRowTally tally_{};
    SpiOsdRows<proto::OsdRow{}> link_rows_;
    SpiOsdRows<proto::OsdSurface::kStatusRow> status_rows_;
    Carrier route_ = Carrier::Spi;
    infra::OptRef<proto::link::FrameRoute> frames_{};
    proto::link::OsdTransport osd_{};
    proto::OsdSurface::InfoWindowCell::Reader info_seen_{};
    infra::Tally vis_writes_{};
    infra::Tally info_writes_{};
    infra::Tally info_failures_{};
    proto::LinkOp::OsdShow show_ = proto::LinkOp::OsdShow::Off;

    std::optional<ShowOwner> opener_{};
    bool reasserted_ = false;

    bool asleep_ = false;
    proto::OsdTarget target_ = proto::OsdTarget::All;

    proto::OsdRotations rotations_{};
};

}
