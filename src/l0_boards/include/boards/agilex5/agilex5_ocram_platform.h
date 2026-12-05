// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "boards/agilex5/agilex5_bridges.h"
#include "hal/ocram_platform.h"
#include "infra/seat.h"

namespace mister::boards::agilex5 {

class OcramPlatform final : public hal::IOcramPlatform {
    TASTY_SEAT_RESIDENT(Main);

public:
    explicit OcramPlatform(const Bridges& bridges) noexcept : bridges_(bridges) {}

    [[nodiscard]] bool f2h_bridge_released() const override;

    void prepare_for_host_stores() override;

    [[nodiscard]] Ex<bool> inherited_entry_on_record() const override;

private:
    const Bridges& bridges_;
};

}
