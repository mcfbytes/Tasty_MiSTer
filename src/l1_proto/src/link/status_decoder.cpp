// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/status_decoder.h"

namespace mister::proto::link {

void StatusDecoder::service() noexcept {
    TASTY_SEAT_BODY(StatusDecoder);

    if (!session_.flush_owed()) {
        ++flush_refusals_;
        return;
    }

    const auto taken = source_.get().take(last_);
    if (!taken) {
        ++read_failures_;
        return;
    }
    if (!*taken)
        return;
    last_ = (*taken)->change;
    if (!session_.adopt_from_core((*taken)->words))
        ++flush_refusals_;
    published_ = session_.status().value();
    cell_.publish(published_);
}

}
