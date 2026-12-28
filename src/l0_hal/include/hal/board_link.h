// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/error.h"
#include "infra/prelude.h"

#include "hal/core_signals.h"
#include "hal/link_standing.h"
#include "hal/ocram_run_edge.h"
#include "hal/reach_lend.h"
#include "hal/pin_sample_source.h"
#include "hal/spi_transport.h"

namespace mister::hal {

class IBoardLink : public ISpiTransport, public ICoreSignals, public IPinSampleSource {
public:
    ~IBoardLink() override = default;
    IBoardLink() = default;
    IBoardLink(const IBoardLink&) = delete;
    IBoardLink& operator=(const IBoardLink&) = delete;

    [[nodiscard]] virtual bool ready() const = 0;

    [[nodiscard]] virtual LinkStanding standing() const noexcept = 0;

    virtual void quiesce() noexcept = 0;

    [[nodiscard]] virtual Ex<void> rearm(ReachLend lend) = 0;

    virtual void ocram_run(OcramRunEdge edge) = 0;

protected:
    IBoardLink(IBoardLink&&) = default;
    IBoardLink& operator=(IBoardLink&&) = default;
};

}
