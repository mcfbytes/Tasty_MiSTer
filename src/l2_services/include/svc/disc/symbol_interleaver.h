// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "infra/seat.h"
#include "proto/types.h"
#include "svc/disc/frame_shaper.h"
#include "svc/disc/track.h"

namespace mister::svc::disc {

class SymbolInterleaver final : public IFrameShaper {
    TASTY_SEAT_RESIDENT(Io);

public:
    void shape(proto::Lba lba, std::span<std::byte, kFullFrameBytes> frame) const noexcept override;
};

}
