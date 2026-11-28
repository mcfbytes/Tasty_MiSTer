// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::os {

class ISystemReset {
public:
    virtual ~ISystemReset() = default;

    [[nodiscard]] virtual Ex<void> restart() = 0;

protected:
    ISystemReset() = default;
    ISystemReset(const ISystemReset&) = default;
    ISystemReset& operator=(const ISystemReset&) = default;
};

}
