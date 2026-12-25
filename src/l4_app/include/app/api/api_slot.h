// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "app/api/api_answer.h"
#include "app/api/api_ask.h"
#include "app/api/client_key.h"
#include "app/api/request_id.h"
#include "infra/seat.h"
#include "infra/xthread/loan_channel.h"

namespace mister::app::api {

struct ApiSlot {
    TASTY_SEAT_MEDIATOR(Api, Ui);
    ClientKey client{};
    RequestId id{};
    ApiAsk ask{};
    ApiAnswer answer{};
};

inline constexpr std::size_t kApiActs = 8;
using ApiChannel = xthread::LoanChannel<ApiSlot, kApiActs, SeatTag::Api, SeatTag::Ui>;

}
