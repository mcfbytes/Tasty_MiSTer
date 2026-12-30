// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/autosave_policy.h"
#include "proto/save_stage_types.h"

namespace mister::app {

struct AutosaveKnobs {
    bool enabled = false;
    std::optional<std::chrono::seconds> saved_toast{};
    proto::SaveCopyCount copies = proto::kSaveCopiesDefault;

    friend constexpr bool operator==(const AutosaveKnobs&, const AutosaveKnobs&) = default;
};

using AutosaveKnobsCell = xthread::Telemetry<AutosaveKnobs, SeatTag::Main>;

}
