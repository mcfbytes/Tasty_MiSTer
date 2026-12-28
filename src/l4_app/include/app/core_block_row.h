// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/core_block_roles.h"
#include "cores/core.h"
#include "hal/spi_transport.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/no_block_roles.h"
#include "proto/link/spi_block_decoder.h"
#include "proto/link/wire.h"
#include "reactor/link_decoder.h"
#include "reactor/wire_token.h"

namespace mister::app {

class CoreBlockRow final : public reactor::ILinkDecoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit constexpr CoreBlockRow(proto::link::SpiBlockDecoder& decoder) noexcept
        : d_(&decoder) {}

    void service(reactor::CoreState& st, reactor::IWireToken& wire) const override {
        TASTY_SEAT_BODY(CoreBlockRow);
        hal::ISpiTransport& link = proto::link::wire_of(wire).port();
        if (const infra::OptRef<cores::Core> core = cores::bound_core(st)) {
            CoreBlockRoles roles{*core};
            d_->service(link, roles);
        } else {
            proto::NoBlockRoles none;
            d_->service(link, none);
        }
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
};

}
