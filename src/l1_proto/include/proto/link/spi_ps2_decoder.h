// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/xthread/counter.h"
#include "infra/seat.h"
#include "infra/prelude.h"
#include "hal/spi_transport.h"
#include "hal/types.h"
#include "proto/link_event.h"
#include "proto/link_port.h"
#include "proto/link_router.h"

namespace mister::proto::link {

class SpiPs2Decoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    using Port = LinkPort<
        LinkEvent::Ps2Control,
        LinkEvent::Ps2ControlEnded,
        LinkEvent::KeyboardLeds>;

    explicit SpiPs2Decoder(ILinkRouter& router) noexcept : out_{router} {}

    void probe(hal::ISpiTransport& link) noexcept;

    void service(hal::ISpiTransport& link) noexcept;

    void forget() noexcept;

    [[nodiscard]] bool active() const noexcept { return true; }

    bool control_owned() const noexcept { return ps2_control_; }

    [[nodiscard]] std::uint32_t errors() const noexcept { return errors_.get(); }

private:
    void count_error_() noexcept { errors_.add(1); }

    Port out_;
    bool ps2_control_ = false;
    static constexpr std::uint16_t kLedPollTicks = 100;
    std::uint16_t led_poll_div_ = 0;
    hal::LinkWord led_seen_{};
    xthread::Counter errors_{};
};

}
