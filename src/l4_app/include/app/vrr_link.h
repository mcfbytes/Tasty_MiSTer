// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "svc/video/modeline.h"
#include "svc/video/vrr.h"

namespace mister::app {

class VrrLink {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] bool plan(
        const svc::video::VrrKnobs& knobs,
        const svc::video::VrrCaps& caps,
        const svc::video::VrrSituation& at
    ) noexcept;

    [[nodiscard]] svc::video::Modeline stretch(const svc::video::Modeline& m) const noexcept;

    void note_applied(bool bit_sent) noexcept { bit_sent_ = bit_sent; }

    [[nodiscard]] svc::video::VrrPackets packets(
        const svc::video::Modeline& applied
    ) const noexcept;

    void note_packets_sent(const svc::video::VrrSituation& at) noexcept;

    [[nodiscard]] bool take_reapply() noexcept;

    [[nodiscard]] bool follows_core_rate() const noexcept {
        return plan_.kind == svc::video::VrrKind::Fabric && bit_sent_;
    }

private:
    svc::video::VrrPlan plan_{};
    bool bit_sent_ = false;
    bool reapply_owed_ = false;
};

}
