// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/lw_view_hold.h"
#include "hal/proven_lw.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::hal {

class ILwViewLender {
public:
    virtual ~ILwViewLender() = default;
    ILwViewLender() = default;
    ILwViewLender(const ILwViewLender&) = delete;
    ILwViewLender& operator=(const ILwViewLender&) = delete;

    [[nodiscard]] virtual Ex<LwViewHold> hold() = 0;

protected:
    [[nodiscard]] static LwViewHold mint(const ProvenLw& lw, LwViewCount& count) noexcept {
        return LwViewHold{lw, count};
    }
};

}
