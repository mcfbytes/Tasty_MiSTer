// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/lw_reach.h"
#include "hal/lw_view_lender.h"
#include "infra/seat.h"

namespace mister::app {

class ProvenLwReach final : public ILwReach {
    TASTY_SEAT_RESIDENT(Main);

public:
    explicit ProvenLwReach(hal::ILwViewLender& lender) noexcept : lender_(lender) {}

    [[nodiscard]] Ex<hal::LwSysWindow> discover(const proto::AxiLwDecl& decl) override;

    [[nodiscard]] bool serves(proto::DirEntryKind kind) const noexcept override {
        TASTY_SEAT_BODY(ProvenLwReach);
        return kind == proto::DirEntryKind::Pad || kind == proto::DirEntryKind::Words;
    }

private:
    hal::ILwViewLender& lender_;
};

}
