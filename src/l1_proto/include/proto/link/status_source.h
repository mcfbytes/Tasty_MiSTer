// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/spi_transport.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/link/status_change.h"
#include "proto/status_word.h"

namespace mister::proto::link {

struct StatusRead {
    StatusChange change{};
    StatusWord words{};
};

class IStatusSource {
public:
    virtual ~IStatusSource() = default;

    [[nodiscard]] virtual Ex<std::optional<StatusRead>> take(
        hal::ISpiTransport& link,
        StatusChange held
    ) noexcept = 0;

protected:
    IStatusSource() = default;
    IStatusSource(const IStatusSource&) = default;
    IStatusSource& operator=(const IStatusSource&) = default;
};

}
