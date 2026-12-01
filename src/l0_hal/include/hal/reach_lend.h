// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "hal/types.h"

namespace mister::hal {

class FabricReachable;

class ReachLend {
public:
    ReachLend() = default;

    [[nodiscard]] static std::optional<ReachLend> of(
        reg::Lend view,
        LwExtent reach,
        const FabricReachable& proof
    ) noexcept;

    [[nodiscard]] reg::Lend view(LwExtent reach) const noexcept;

    [[nodiscard]] bool lent() const noexcept { return bytes_ != std::array<std::byte, 8>{}; }

private:
    explicit ReachLend(const reg::Lend& view) noexcept;

    alignas(std::uint32_t) std::array<std::byte, 8> bytes_{};
};

static_assert(
    sizeof(ReachLend) == 8 && alignof(ReachLend) == 4 && std::is_trivially_copyable_v<ReachLend>
);

}
