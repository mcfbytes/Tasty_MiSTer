// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

namespace mister::hal {

class LwViewHold;

struct LwViewKeep {
    void operator()(LwViewHold* h) const noexcept;
};

using KeptView = std::unique_ptr<LwViewHold, LwViewKeep>;

}
