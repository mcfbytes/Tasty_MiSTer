// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/system_reset.h"

namespace mister::testing {

class RecordingSystemReset final : public os::ISystemReset {
public:
    [[nodiscard]] Ex<void> restart() override {
        ++restarts;
        return {};
    }

    std::size_t restarts = 0;
};

}
