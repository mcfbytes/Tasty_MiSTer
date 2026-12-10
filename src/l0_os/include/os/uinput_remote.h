// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"
#include "os/key_injector.h"

namespace mister::os {

class UinputRemote final : public IKeyInjector {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr const char* kName = "MiSTer HDMI-CEC remote";

    [[nodiscard]] Ex<void> open() noexcept override;
    void key(std::uint16_t code, bool down) noexcept override;

private:
    UniqueFd fd_{};
};

}
