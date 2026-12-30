// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/block_grant.h"
#include "hal/ocram.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "os/uio_line_ref.h"

namespace mister::app {

struct EvtGrantBody {
    hal::ocram::RingLend ring{};
    os::UioLineRef line{};

    [[nodiscard]] bool live() const noexcept {
        return ring.lent() && ring.desc().kind() == hal::ocram::RingDesc::Kind::Evt;
    }
};

struct EvtGrant : BlockGrant<EvtGrantBody> {

    [[nodiscard]] bool live() const noexcept { return body.live(); }
};

static_assert(BlockGrantRecord<EvtGrant>);
using EvtGrantCell = xthread::Telemetry<EvtGrant, SeatTag::Main>;

}
