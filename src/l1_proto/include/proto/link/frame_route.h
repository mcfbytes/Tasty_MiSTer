// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link/capture_frame.h"
#include "proto/link/frame_lane.h"
#include "proto/link/frame_ticket.h"
#include "proto/link_frame.h"
#include "proto/link_sel.h"
#include "proto/types.h"

namespace mister::proto::link {

class FrameRoute {
    TASTY_SEAT_RESIDENT(RT);

public:
    FrameRoute() noexcept = default;
    FrameRoute(const FrameRoute&) = delete;
    FrameRoute& operator=(const FrameRoute&) = delete;

    void bind(IFrameLane& lane) noexcept;
    void unbind() noexcept;

    [[nodiscard]] ILinkFrame& frame(ILinkFrame& on_link) noexcept;

    [[nodiscard]] infra::OptRef<ILinkFrame> lane() noexcept;

    [[nodiscard]] bool off_link() const noexcept { return lane_.has_value() && !suspended_; }

    void settle(bool park_asked) noexcept;

    [[nodiscard]] bool busy() const noexcept;

    [[nodiscard]] bool drained() const noexcept;

    [[nodiscard]] bool takes(LinkSel sel, FioWordCount words) const noexcept;

    [[nodiscard]] bool has_room(LinkSel sel, FioWordCount words) const noexcept;

    [[nodiscard]] bool ide_frames() const noexcept;

    [[nodiscard]] FrameTicket ticket() const noexcept;
    [[nodiscard]] FramePlay play_of(FrameTicket ticket) const noexcept;

    [[nodiscard]] bool captures() const noexcept;
    [[nodiscard]] Ex<void> capture(const CaptureFrame& frame);

    void suspend() noexcept;
    void resume() noexcept;

    [[nodiscard]] bool suspended() const noexcept { return suspended_; }

private:
    infra::OptRef<IFrameLane> lane_{};
    bool suspended_ = false;
};

}
