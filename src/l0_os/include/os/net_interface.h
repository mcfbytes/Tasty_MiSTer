// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"

namespace mister::os {

using MacOctets = std::array<std::byte, 6>;

class NetInterface {
    TASTY_SEAT_EXEMPT(component);

public:
    struct Index {
        int v = 0;
        friend constexpr bool operator==(Index, Index) = default;
    };

    [[nodiscard]] static Ex<NetInterface> open(std::string_view name) noexcept;

    [[nodiscard]] Ex<Index> index() const noexcept;
    [[nodiscard]] Ex<MacOctets> hardware_address() const noexcept;

    [[nodiscard]] Ex<void> set_hardware_address(MacOctets address) const noexcept;

    [[nodiscard]] Ex<void> raise() const noexcept;
    [[nodiscard]] Ex<void> lower() const noexcept;

private:
    static constexpr std::size_t kNameBytes = 16;
    using Name = infra::FixedStr<kNameBytes, infra::StrFit::Clip>;

    NetInterface(infra::UniqueFd control, Name name) noexcept
        : control_(std::move(control)),
          name_(name) {}

    infra::UniqueFd control_;
    Name name_;
};

}
