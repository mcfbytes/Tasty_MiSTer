// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>
#include <type_traits>

#include "app/api/api_reason.h"
#include "app/core_name.h"
#include "app/game_id.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::app::api {

enum class ApiPhase : std::uint8_t { None, Loading, Running, Failed };

[[nodiscard]] constexpr std::string_view name(ApiPhase phase) noexcept {
    switch (phase) {
        case ApiPhase::None:
            return "none";
        case ApiPhase::Loading:
            return "loading";
        case ApiPhase::Running:
            return "running";
        case ApiPhase::Failed:
            return "failed";
    }
    return {};
}

struct ApiSession {
    TASTY_SEAT_EXEMPT(const_shared);
    ApiPhase phase = ApiPhase::None;
    ApiReason reason = ApiReason::CoreFailed;

    proto::BindGeneration gen{1};
    CoreName name{};
    CoreName conf_name{};
    GameId::Body game_id{};

    friend constexpr bool operator==(const ApiSession&, const ApiSession&) noexcept = default;
};

static_assert(std::is_trivially_copyable_v<ApiSession>);

using ApiSessionCell = xthread::Telemetry<ApiSession, SeatTag::Ui>;

}
