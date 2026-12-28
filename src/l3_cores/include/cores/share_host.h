// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/share_page.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::cores {

class IShareHost {
public:
    virtual ~IShareHost() = default;

    [[nodiscard]] virtual Ex<void> bind(const ISharePage& page) = 0;

    virtual void reset() noexcept = 0;

    virtual void serve(ISharePage& page) noexcept = 0;

protected:
    IShareHost() = default;
};

}
