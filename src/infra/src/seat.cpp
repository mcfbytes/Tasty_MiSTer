// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/seat.h"

#include <cstdio>

#include "infra/persist.h"

namespace mister::infra {
namespace {

thread_local SeatTag g_seat TASTY_PERSIST(proc, seat_current) = SeatTag::Unbound;

}

SeatTag current_seat() noexcept {
    return g_seat;
}

SeatTag adopt_seat_tag(SeatTag t) noexcept {
    const SeatTag prev = g_seat;
    g_seat = t;
    return prev;
}

}
