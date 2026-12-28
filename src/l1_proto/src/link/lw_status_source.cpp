// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/snapshot_status_source.h"

namespace mister::proto::link {

void SnapshotStatusSource::bind(
    infra::OptRef<const StatusSnapshotCell> src,
    BuildGeneration gen
) noexcept {
    TASTY_SEAT_BODY(SnapshotStatusSource);
    src_ = src;
    gen_ = src ? gen : BuildGeneration{};

    reader_.forget();
}

Ex<std::optional<StatusRead>> SnapshotStatusSource::take(
    hal::ISpiTransport&,
    StatusChange
) noexcept {
    TASTY_SEAT_BODY(SnapshotStatusSource);
    if (!src_ || !gen_.built() || !reader_.take_if_changed(*src_, scratch_))
        return std::nullopt;
    if (scratch_.gen != gen_) {
        stale_.add();
        return std::nullopt;
    }
    adopted_.add();
    return std::optional<StatusRead>{
        StatusRead{.change = StatusChange::of(scratch_.stflg), .words = scratch_.words}
    };
}

}
