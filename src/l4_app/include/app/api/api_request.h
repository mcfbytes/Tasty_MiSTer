// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <expected>

#include "app/api/api_ask.h"
#include "app/api/api_method.h"
#include "app/api/request_id.h"
#include "app/api/request_refusal.h"
#include "infra/json_in.h"
#include "infra/seat.h"

namespace mister::app::api {

inline constexpr infra::JsonInteger kApiProtocol{0};
inline constexpr infra::JsonInteger kApiRevision{0};

enum class Greeting : std::uint8_t { Awaited, Done };

struct ApiRequest {
    TASTY_SEAT_EXEMPT(component);
    RequestId id{};
    ApiMethod method = ApiMethod::Hello;
    ApiTopicSet topics{};
    ApiAsk ask{};
};

[[nodiscard]] std::expected<ApiRequest, RequestRefusal> read_request(
    const infra::JsonValue& line,
    Greeting greeting
) noexcept;

}
