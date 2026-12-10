// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string_view>
#include <type_traits>

#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::os::connect {

class HostName {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kMaxBytes = 63;
    [[nodiscard]] static Ex<HostName> parse(std::string_view text) noexcept;

    [[nodiscard]] std::string_view view() const noexcept { return text_.view(); }

    friend bool operator==(const HostName&, const HostName&) = default;

private:
    FixedStr<kMaxBytes + 1, StrFit::Clip> text_{};
};

static_assert(std::is_trivially_copyable_v<HostName>);

}
