// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/core_block_roles.h"
#include "app/slot_bindings.h"
#include "cores/core.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/link/spi_block_decoder.h"
#include "proto/link/wire.h"
#include "reactor/link_decoder.h"
#include "reactor/wire_token.h"

namespace mister::app {

class CoreBlockRow final : public reactor::ILinkDecoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    constexpr CoreBlockRow(proto::link::SpiBlockDecoder& decoder, SlotBindings& bindings) noexcept
        : d_(&decoder),
          bindings_(&bindings) {}

    void service(reactor::CoreState& st, reactor::IWireToken& wire) const override {
        TASTY_SEAT_BODY(CoreBlockRow);
        CoreBlockRoles roles = bindings_->block_roles(cores::bound_core(st));
        d_->service(proto::link::wire_of(wire).port(), bindings_->slots(), roles);
    }

    constexpr bool active() const override {
        TASTY_SEAT_BODY(CoreBlockRow);
        return d_->active();
    }

    infra::Tally claim_count() const override {
        TASTY_SEAT_BODY(CoreBlockRow);
        return d_->osd_claims();
    }

private:
    proto::link::SpiBlockDecoder* d_;
    SlotBindings* bindings_;
};

}
