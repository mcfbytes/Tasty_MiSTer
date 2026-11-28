// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string>

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/fbdev_probe.h"

namespace mister::testing {

class FixedFbdevProbe final : public os::IFbdevProbe {
public:
    explicit FixedFbdevProbe(Ex<os::IFbdevProbe::Facts> answer) : answer_(answer) {}

    [[nodiscard]] Ex<os::IFbdevProbe::Facts> read(const char* node) const override {
        ++reads;
        last_node = node != nullptr ? node : "";
        return answer_;
    }

    void answer(Ex<os::IFbdevProbe::Facts> a) { answer_ = a; }

    mutable std::size_t reads = 0;
    mutable std::string last_node;

private:
    Ex<os::IFbdevProbe::Facts> answer_;
};

}
