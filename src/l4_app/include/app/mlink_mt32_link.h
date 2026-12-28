// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/mt32_link.h"
#include "infra/seat.h"

namespace mister::app {

class MlinkMt32Link final : public IMt32Link {
    TASTY_SEAT_RESIDENT(Ui);

public:
    MlinkMt32Link() = default;

    [[nodiscard]] bool listening() const override;
    [[nodiscard]] bool sysex(const Mt32SysEx& message) override;
};

}
