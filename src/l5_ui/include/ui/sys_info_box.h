// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "app/video_modes.h"
#include "infra/seat.h"
#include "os/connect/ipv4_addr.h"
#include "os/deadline.h"
#include "os/smart_battery.h"
#include "proto/types.h"

namespace mister::ui {

struct PageContext;

class SysInfoBox {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::chrono::seconds kPeriod{2};

    struct Facts {
        std::optional<os::connect::Ipv4Addr> wired{};
        std::optional<os::connect::Ipv4Addr> wifi{};
        app::VideoModes video{};
        std::optional<os::SmartBattery> battery{};
        friend bool operator==(const Facts&, const Facts&) = default;
    };

    void open(PageContext& ctx);

    void tick(PageContext& ctx);

    void refresh(const Facts& facts);

    [[nodiscard]] std::string row_text(proto::OsdRow row) const;

private:
    [[nodiscard]] bool battery_turn_() const noexcept;
    [[nodiscard]] std::string upper_line_() const;
    [[nodiscard]] std::string lower_line_() const;

    Facts facts_{};
    os::Deadline due_{os::Deadline::immediate()};

    std::uint8_t turn_ = 0;
};

}
