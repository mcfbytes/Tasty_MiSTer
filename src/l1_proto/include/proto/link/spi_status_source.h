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
    [[nodiscard]] Ex<std::optional<StatusRead>> take(
        hal::ISpiTransport& link,
        StatusChange held
    ) noexcept override;
};

}
