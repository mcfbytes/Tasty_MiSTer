// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/link/capture_frame.h"
#include "proto/link/frame_ticket.h"
#include "proto/link_frame.h"
#include "proto/link_sel.h"
#include "proto/types.h"

namespace mister::proto::link {

class IFrameLane : public ILinkFrame {
public:
    virtual void settle() noexcept = 0;

    [[nodiscard]] virtual bool busy() const noexcept = 0;

    [[nodiscard]] virtual bool drained() const noexcept = 0;

    [[nodiscard]] virtual bool takes(LinkSel sel, FioWordCount words) const noexcept = 0;

    [[nodiscard]] virtual bool has_room(LinkSel sel, FioWordCount words) const noexcept = 0;

    [[nodiscard]] virtual FrameTicket ticket() const noexcept = 0;
    [[nodiscard]] virtual FramePlay play_of(FrameTicket ticket) const noexcept = 0;

    [[nodiscard]] virtual bool ide_frames() const noexcept = 0;

    [[nodiscard]] virtual bool captures() const noexcept = 0;

    [[nodiscard]] virtual Ex<void> capture(const CaptureFrame& frame) = 0;

    virtual void abandon() noexcept = 0;

    virtual void suspend() noexcept = 0;
    virtual void resume() noexcept = 0;

protected:
    IFrameLane() = default;
    IFrameLane(const IFrameLane&) = default;
    IFrameLane& operator=(const IFrameLane&) = default;
};

}
