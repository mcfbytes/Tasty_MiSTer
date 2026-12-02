// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "hal/spi_transport.h"
#include "proto/link/status_change.h"
#include "proto/link/status_source.h"
#include "proto/status_word.h"

namespace mister::proto::link {

class SpiStatusSource final : public IStatusSource {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit SpiStatusSource(hal::ISpiTransport& link) noexcept : link_(link) {}

    [[nodiscard]] Ex<std::optional<StatusRead>> take(StatusChange held) noexcept override;

private:
    hal::ISpiTransport& link_;
};

}
