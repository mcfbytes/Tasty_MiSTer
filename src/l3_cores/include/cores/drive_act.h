// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "infra/indexed_array.h"
#include "proto/types.h"

namespace mister::cores {

enum class DriveAct : std::uint8_t {
    Remove,
    Add,
    EjectAll,
};

inline constexpr std::array kDriveActs{DriveAct::Remove, DriveAct::Add, DriveAct::EjectAll};

[[nodiscard]] constexpr std::optional<DriveAct> drive_act_at(proto::FieldValue choice) noexcept {
    if (!choice.within(proto::FieldCount::saturating(kDriveActs.size())))
        return std::nullopt;
    return infra::at_index(kDriveActs, choice);
}

[[nodiscard]] constexpr proto::FieldValue choice_of(DriveAct act) noexcept {
    constexpr auto kActCount = proto::FieldCount::saturating(kDriveActs.size());
    proto::FieldValue at{};
    for (const DriveAct each : kDriveActs) {
        if (each == act)
            return at;
        at = at.cycled_forward(kActCount);
    }
    return at;
}

static_assert(
    drive_act_at(choice_of(DriveAct::Remove)) == DriveAct::Remove
    && drive_act_at(choice_of(DriveAct::Add)) == DriveAct::Add
    && drive_act_at(choice_of(DriveAct::EjectAll)) == DriveAct::EjectAll
);

}
