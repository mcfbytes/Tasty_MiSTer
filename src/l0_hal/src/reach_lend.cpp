// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/reach_lend.h"

#include <cstddef>
#include <cstring>

#include "hal/fabric_reachable.h"
#include "hal/reg_lend.h"
#include "infra/prelude.h"
#include "os/map_length.h"

namespace mister::hal {

static_assert(sizeof(volatile std::byte*) <= sizeof(std::array<std::byte, 8>));

ReachLend::ReachLend(const reg::Lend& view) noexcept {
    std::memcpy(bytes_.data(), &view.base_, sizeof view.base_);
}

std::optional<ReachLend> ReachLend::of(
    reg::Lend view,
    LwExtent reach,
    const FabricReachable& proof
) noexcept {
    static_cast<void>(proof);
    if (!view.lent() || os::MapLength{view.size()} < reach.map_length())
        return std::nullopt;
    return ReachLend{view};
}

reg::Lend ReachLend::view(LwExtent reach) const noexcept {
    volatile std::byte* base = nullptr;
    std::memcpy(&base, bytes_.data(), sizeof base);
    if (base == nullptr)
        return reg::Lend{};
    return reg::Lend{base, reach.map_length().bytes()};
}

}
