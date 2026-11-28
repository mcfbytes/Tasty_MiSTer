// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::hal {

class FabricWitness;

class FabricReachable {
public:
    FabricReachable(const FabricReachable&) = delete;
    FabricReachable& operator=(const FabricReachable&) = delete;
    FabricReachable(FabricReachable&&) noexcept = default;
    FabricReachable& operator=(FabricReachable&&) noexcept = default;
    ~FabricReachable() = default;

private:
    friend class FabricWitness;
    FabricReachable() noexcept = default;
};

}
