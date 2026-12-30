// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "hal/ocram.h"
#include "infra/seat_owner_io.h"

namespace mister::app {

using EvtReader = hal::ocram::RingReader<seat_owner::Io>;
using EvtRecord = EvtReader::Record;

enum class EvtTake : std::uint8_t {
    Taken,
    Last,
    Later,
    Stray,
};

class IEvtTaker {
public:
    virtual ~IEvtTaker() = default;
    [[nodiscard]] virtual EvtTake take_record(
        const EvtRecord& rec,
        const EvtReader& ring
    ) noexcept = 0;

    [[nodiscard]] virtual bool holds_ring() const noexcept { return false; }

protected:
    IEvtTaker() = default;
    IEvtTaker(const IEvtTaker&) = default;
    IEvtTaker& operator=(const IEvtTaker&) = default;
};

}
