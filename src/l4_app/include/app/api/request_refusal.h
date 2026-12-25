// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/api/request_id.h"
#include "infra/fixed_str.h"

namespace mister::app::api {

struct RequestRefusal {
    enum class Kind : std::uint8_t {
        NotARequest,
        UnknownMethod,
        BadParams,
        HelloRequired,
        UnsupportedProtocol,
    };
    Kind kind = Kind::NotARequest;
    std::optional<RequestId> id{};

    infra::FixedStr<62, infra::StrFit::Reject> member{};
};

}
