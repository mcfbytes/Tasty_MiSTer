// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "hal/loader_decl.h"
#include "os/delay.h"

namespace mister::boards::agilex5 {

enum class ManagerState : std::uint8_t { Operating, Other, Unreadable };

[[nodiscard]] ManagerState read_state(const hal::LoaderDecl& loader) noexcept;

class SettledLoad;

[[nodiscard]] SettledLoad read_settled(const hal::LoaderDecl& loader, os::IDelay& delay) noexcept;

class SettledLoad {
public:
    static constexpr std::chrono::microseconds kInterval{20'000};

    [[nodiscard]] bool operating() const noexcept {
        return settled_ && state_ == ManagerState::Operating;
    }

private:
    friend SettledLoad read_settled(const hal::LoaderDecl& loader, os::IDelay& delay) noexcept;

    SettledLoad(ManagerState state, bool settled) noexcept : state_(state), settled_(settled) {}

    ManagerState state_;
    bool settled_;
};

}
