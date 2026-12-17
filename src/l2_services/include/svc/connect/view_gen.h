// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "infra/serial.h"

namespace mister::svc::connect {

struct ViewGen {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::ThroughZero<std::uint32_t>;

    [[nodiscard]] constexpr ViewGen next() const noexcept { return infra::serial::next(*this); }

    friend constexpr bool operator==(ViewGen, ViewGen) = default;
};

static_assert(std::is_trivially_copyable_v<ViewGen>);
static_assert(std::has_unique_object_representations_v<ViewGen>);
static_assert(sizeof(ViewGen) == sizeof(std::uint32_t));

}
