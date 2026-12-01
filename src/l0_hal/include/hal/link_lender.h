// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/reach_lend.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::hal {

class ILinkLender {
public:
    virtual ~ILinkLender() = default;
    ILinkLender() = default;
    ILinkLender(const ILinkLender&) = delete;
    ILinkLender& operator=(const ILinkLender&) = delete;

    [[nodiscard]] virtual Ex<ReachLend> lend() = 0;

    virtual void withdraw() noexcept = 0;
};

}
