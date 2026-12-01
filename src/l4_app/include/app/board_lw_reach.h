// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/core_terms.h"
#include "app/lw_reach.h"
#include "infra/seat.h"

namespace mister::app {

class BoardLwReach final : public ILwReach {
    TASTY_SEAT_RESIDENT(Main);

public:
    explicit BoardLwReach(const CoreTerms& terms) noexcept : terms_(terms) {}

    [[nodiscard]] Ex<hal::LwSysWindow> discover(const proto::AxiLwDecl& decl) override;

    [[nodiscard]] bool serves(proto::DirEntryKind) const noexcept override {
        TASTY_SEAT_BODY(BoardLwReach);
        return true;
    }

private:
    const CoreTerms& terms_;
};

}
