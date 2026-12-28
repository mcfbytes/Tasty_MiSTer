// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/xml_kind.h"
#include "app/ui_request_ring.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::testing {

template <class A>
    requires mister::infra::AlternativeOf<A, mister::app::UiRequest>
[[nodiscard]] inline mister::proto::CorrelationTag ask_for(
    mister::app::UiRequestRing& ring,
    const A& alt
) noexcept {
    const mister::SeatScope stands_in_for_ui{mister::SeatTag::Ui};
    return ring.push(alt);
}

}
