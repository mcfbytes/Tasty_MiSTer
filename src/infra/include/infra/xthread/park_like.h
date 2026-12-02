// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "infra/park_timeout.h"

namespace mister::infra::xthread {

template <class P>
concept ParkLike = requires(P& p, infra::ParkTimeout ms) {
    { p.arm() } noexcept;
    { p.wait(ms) } noexcept;
    { p.disarm() } noexcept;
};

template <class P>
concept ParkLikeRef = std::is_lvalue_reference_v<P> && ParkLike<std::remove_reference_t<P>>;

}
