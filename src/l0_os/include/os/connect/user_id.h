// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/types.h>

#include <type_traits>

namespace mister::os::connect {

struct UserId {

    ::uid_t v = ~::uid_t{0};

    [[nodiscard]] constexpr bool is_root() const noexcept { return v == 0; }

    friend constexpr bool operator==(UserId, UserId) = default;
};

static_assert(std::is_trivially_copyable_v<UserId>);
static_assert(!UserId{}.is_root());

}
