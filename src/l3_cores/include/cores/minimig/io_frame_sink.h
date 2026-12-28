// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/image_sink.h"
#include "proto/session_params.h"
#include "proto/types.h"

namespace mister::cores::minimig {

class IoFrameSink final : public proto::IImageSink {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Tally {
        infra::Tally frames{};
        infra::Tally refused{};
        infra::Tally faults{};
    };

    [[nodiscard]] Ex<void> begin(
        proto::link::Wire& wire,
        proto::WideIoIndex index,
        const proto::SessionParams& params
    ) override;

    [[nodiscard]] Ex<void> write(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> data
    ) override;
    [[nodiscard]] Ex<void> end(proto::link::Wire& wire) override;

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

private:
    Tally tally_{};
};

struct FrameLane {
    IoFrameSink& sink;
    proto::link::Wire& wire;

    [[nodiscard]] Ex<void> write(std::span<const std::uint8_t> frame) const {
        return sink.write(wire, frame);
    }
};

}
