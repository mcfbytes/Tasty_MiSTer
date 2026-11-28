// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/fbdev_probe.h"

namespace mister::os {

class LinuxFbdevProbe final : public IFbdevProbe {
public:
    [[nodiscard]] Ex<Facts> read(const char* node) const override;
};

}
