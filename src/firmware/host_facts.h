// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "boot_facts.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "ui/host_sample.h"
#include "ui/host_sampler.h"

namespace mister::ui {
class ConnectPort;
class MenuModel;
class StatusPort;
}

namespace mister::fw {

class HostFacts : public ui::IHostSampler {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr SeatTag kSeat = SeatTag::Ui;

    HostFacts(
        BootFacts boot,
        const ui::ConnectPort& connect,
        const ui::StatusPort& status,
        const ui::MenuModel& menu
    ) noexcept;
    HostFacts(const HostFacts&) = delete;
    HostFacts& operator=(const HostFacts&) = delete;

    [[nodiscard]] ui::HostSample snapshot() override;

private:
    BootFacts boot_;

    std::optional<std::chrono::sys_days> build_day_{};
    const ui::ConnectPort& connect_;
    const ui::StatusPort& status_;

    const ui::MenuModel& menu_;
    bool splash_spent_ = false;

    proto::FileSize avail_{};

    bool usb_mounted_ = false;

    bool bt_up_ = false;
};

}
