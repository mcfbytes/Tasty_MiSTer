// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "hal/loader_decl.h"
#include "os/delay.h"

namespace mister::boards::agilex5 {

enum class ManagerState : std::uint8_t { Operating, Unknown, Other, Unreadable };

[[nodiscard]] ManagerState read_state(const hal::LoaderDecl& loader) noexcept;

enum class CoreWitness : std::uint8_t { None, Operating, BootCoreUnknown };

[[nodiscard]] CoreWitness core_witness(const hal::LoaderDecl& loader, ManagerState state) noexcept;

[[nodiscard]] inline bool holds_a_core(const hal::LoaderDecl& loader, ManagerState state) noexcept {
    return core_witness(loader, state) != CoreWitness::None;
}

void report_unknown_state(const hal::LoaderDecl& loader) noexcept;

class SettledLoad;

[[nodiscard]] SettledLoad read_settled(const hal::LoaderDecl& loader, os::IDelay& delay) noexcept;

class SettledLoad {
public:
    static constexpr std::chrono::microseconds kInterval{20'000};

    [[nodiscard]] bool operating() const noexcept {
        return settled_ && state_ == ManagerState::Operating;
    }

    [[nodiscard]] CoreWitness witness(const hal::LoaderDecl& loader) const noexcept {
        return settled_ ? core_witness(loader, state_) : CoreWitness::None;
    }

    [[nodiscard]] bool holds_a_core(const hal::LoaderDecl& loader) const noexcept {
        return witness(loader) != CoreWitness::None;
    }

private:
    friend SettledLoad read_settled(const hal::LoaderDecl& loader, os::IDelay& delay) noexcept;

    SettledLoad(ManagerState state, bool settled) noexcept : state_(state), settled_(settled) {}

    ManagerState state_;
    bool settled_;
};

}
