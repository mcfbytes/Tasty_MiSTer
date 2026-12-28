// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/status_decoder.h"

namespace mister::proto::link {

void StatusDecoder::service(Wire& wire) noexcept {
    TASTY_SEAT_BODY(StatusDecoder);

    if (!session_.flush_owed(wire)) {
        flush_refusals_.add();
        return;
    }

    const auto taken = source_.get().take(wire.port(), last_);
    if (!taken) {
        read_failures_.add();
        return;
    }
    if (!*taken)
        return;
    last_ = (*taken)->change;
    if (!session_.adopt_from_core(wire, (*taken)->words))
        flush_refusals_.add();
    published_ = session_.status().value();
    cell_.publish(published_);
}

}
