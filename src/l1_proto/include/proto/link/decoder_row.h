// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "proto/link/wire.h"
#include "reactor/link_decoder.h"
#include "reactor/wire_token.h"

namespace mister::proto::link {

template <class D>
class DecoderRow final : public reactor::ILinkDecoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit constexpr DecoderRow(D& d) noexcept : d_(&d) {}

    void service(reactor::CoreState&, reactor::IWireToken& wire) const override {
        TASTY_SEAT_BODY(DecoderRow);
        d_->service(wire_of(wire));
    }

    constexpr bool active() const override {
        TASTY_SEAT_BODY(DecoderRow);
        return d_->active();
    }

    infra::Tally claim_count() const override {
        TASTY_SEAT_BODY(DecoderRow);
        if constexpr (requires { d_->osd_claims(); }) {
            return d_->osd_claims();
        } else {
            return {};
        }
    }

private:
    D* d_;
};

}
