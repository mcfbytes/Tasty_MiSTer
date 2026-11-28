// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/system_reset.h"

namespace mister::os {

class LinuxSystemReset final : public ISystemReset {
public:
    [[nodiscard]] Ex<void> restart() override;
};

}
