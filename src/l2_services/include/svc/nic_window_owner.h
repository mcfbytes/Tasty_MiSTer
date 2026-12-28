// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/tally.h"

namespace mister::svc {

namespace detail {

void nic_window_owner_is_unproven();
}

class NicWindowOwner {
public:
    struct Evidence {
        std::string_view record{};
        std::string_view core{};
        bool outside_kernel = false;
        infra::Tally commands{};
        infra::Tally malformed{};
        infra::Tally unread{};
    };

    [[nodiscard]] static constexpr bool holds(const Evidence& e) noexcept {
        return !e.record.empty()
            && !e.core.empty()
            && e.outside_kernel
            && e.commands != infra::Tally{}
        && e.malformed == infra::Tally{}
        && e.unread == infra::Tally{};
    }

    [[nodiscard]] static consteval NicWindowOwner proven(const Evidence& e) {
        if (!holds(e))
            detail::nic_window_owner_is_unproven();
        return NicWindowOwner{};
    }

private:
    constexpr NicWindowOwner() = default;
};

}
