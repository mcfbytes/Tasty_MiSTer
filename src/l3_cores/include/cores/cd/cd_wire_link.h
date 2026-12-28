// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "cores/cd/cd_link.h"
#include "cores/cd/cd_wire_port.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/image_sink.h"
#include "proto/link/wire.h"

namespace mister::cores::cd {

class CdWireLink final : public ICdLink {
    TASTY_SEAT_RESIDENT(RT);

public:
    CdWireLink(CdWirePort& port, proto::link::Wire& wire, proto::IImageSink& sink) noexcept
        : port_(port),
          wire_(wire),
          sink_(sink) {}

    ~CdWireLink() override = default;
    CdWireLink(const CdWireLink&) = delete;
    CdWireLink& operator=(const CdWireLink&) = delete;

    [[nodiscard]] Ex<void> send_data(
        IoIndex io_index,
        std::span<const std::byte> payload
    ) override {
        TASTY_SEAT_BODY(CdWireLink);
        return port_.send_data(wire_, io_index, payload, sink_);
    }

    [[nodiscard]] Ex<void> send_status(std::span<const hal::LinkWord> words) override {
        TASTY_SEAT_BODY(CdWireLink);
        return port_.send_status(wire_, words);
    }

    bool can_send_data(cdwire::Selector selector) override {
        TASTY_SEAT_BODY(CdWireLink);
        return port_.can_send_data(wire_.port(), selector);
    }

    [[nodiscard]] bool egress_bound() const noexcept override {
        TASTY_SEAT_BODY(CdWireLink);
        return true;
    }

    [[nodiscard]] bool egress_idle() const noexcept override {
        TASTY_SEAT_BODY(CdWireLink);
        return port_.egress_idle(wire_);
    }

    [[nodiscard]] Ex<void> submit_sector(const CdSectorAct& act) override {
        TASTY_SEAT_BODY(CdWireLink);
        return port_.submit_sector(wire_, act);
    }

private:
    CdWirePort& port_;
    proto::link::Wire& wire_;
    proto::IImageSink& sink_;
};

}
