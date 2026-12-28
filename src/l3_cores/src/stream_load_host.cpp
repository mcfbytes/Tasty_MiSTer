// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/stream_load_host.h"

#include "infra/prelude.h"

namespace mister::cores {

Ex<proto::SessionParams> StreamLoadHost::stream_opening(const StreamAsk& ask) {
    TASTY_SEAT_BODY(StreamLoadHost);
    tx_.opened(ask);
    proto::SessionParams params{};
    params.ext = tx_.ext();
    return params;
}

void StreamLoadHost::stream_closed(proto::link::Wire&, const StreamLoadEnd& end) noexcept {
    TASTY_SEAT_BODY(StreamLoadHost);
    last_index_ = end.index;
    transfers_.add();
    chunks_ += kChunk.blocks_covering(end.bytes);
    tx_.closed(end);
}

Ex<void> StreamLoadHost::mount(IoIndex slot, const MountedPath&) {

    mount_refusals_.add();
    return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
}

}
