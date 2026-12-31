// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/frame_route.h"

namespace mister::proto::link {

void FrameRoute::bind(IFrameLane& lane) noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    lane_ = infra::OptRef<IFrameLane>{lane};
    if (suspended_) {
        lane.suspend();
    } else {
        lane.resume();
    }
}

void FrameRoute::unbind() noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    if (lane_)
        lane_->suspend();
    lane_.reset();
}

ILinkFrame& FrameRoute::frame(ILinkFrame& on_link) noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    if (off_link())
        return *lane_;
    return on_link;
}

infra::OptRef<ILinkFrame> FrameRoute::lane() noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    if (off_link())
        return infra::OptRef<ILinkFrame>{*lane_};
    return {};
}

void FrameRoute::settle(bool park_asked) noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    if (!off_link())
        return;
    lane_->settle();
    if (park_asked)
        lane_->abandon();
}

bool FrameRoute::busy() const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return off_link() && lane_->busy();
}

bool FrameRoute::drained() const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return !lane_ || lane_->drained();
}

bool FrameRoute::takes(LinkSel sel, FioWordCount words) const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return off_link() && lane_->takes(sel, words);
}

bool FrameRoute::has_room(LinkSel sel, FioWordCount words) const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return off_link() && lane_->has_room(sel, words);
}

bool FrameRoute::ide_frames() const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return off_link() && lane_->ide_frames();
}

FrameTicket FrameRoute::ticket() const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return lane_ ? lane_->ticket() : FrameTicket{};
}

FramePlay FrameRoute::play_of(FrameTicket ticket) const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return lane_ ? lane_->play_of(ticket) : FramePlay::Abandoned;
}

bool FrameRoute::captures() const noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    return off_link() && lane_->captures();
}

Ex<void> FrameRoute::capture(const CaptureFrame& frame) {
    TASTY_SEAT_BODY(FrameRoute);
    if (!captures())
        return std::unexpected(frame.opcode.refusal(Errc::negotiation, ERR_SITE()));
    return lane_->capture(frame);
}

void FrameRoute::suspend() noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    if (suspended_)
        return;
    suspended_ = true;
    if (lane_)
        lane_->suspend();
}

void FrameRoute::resume() noexcept {
    TASTY_SEAT_BODY(FrameRoute);
    if (!suspended_)
        return;
    suspended_ = false;
    if (lane_)
        lane_->resume();
}

}
