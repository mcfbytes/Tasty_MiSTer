// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "hal/sys_block.h"
#include "proto/build_generation.h"
#include "proto/link/status_change.h"
#include "proto/link/status_snapshot.h"
#include "proto/link/status_source.h"
#include "proto/status_word.h"

namespace mister::proto::link {

class SnapshotStatusSource final : public IStatusSource {
    TASTY_SEAT_RESIDENT(RT);

public:
    void bind(infra::OptRef<const StatusSnapshotCell> src, BuildGeneration gen) noexcept;

    [[nodiscard]] Ex<std::optional<StatusRead>> take(
        hal::ISpiTransport&,
        StatusChange
    ) noexcept override;

    [[nodiscard]] infra::Tally adopted() const noexcept { return adopted_; }

    [[nodiscard]] infra::Tally stale() const noexcept { return stale_; }

private:
    infra::OptRef<const StatusSnapshotCell> src_{};
    StatusSnapshotCell::Reader reader_{};
    BuildGeneration gen_{};
    infra::Tally adopted_{};
    infra::Tally stale_{};
    StatusSnapshot scratch_{};
};

}
