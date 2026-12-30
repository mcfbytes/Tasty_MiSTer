// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "cores/mac/sonic_quad.h"
#include "cores/mac/sonic_registers.h"
#include "cores/mac/sonic_word.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

struct SonicCommand {
    enum class Kind : std::uint8_t { RegisterWrite = 0, Reset = 1 };

    svc::NicSlotWord word{};

    [[nodiscard]] constexpr bool valid() const noexcept { return (word.v & 1u) != 0u; }

    [[nodiscard]] constexpr Kind kind() const noexcept {
        return static_cast<Kind>((word.v >> 1) & 7u);
    }

    [[nodiscard]] constexpr SonicReg reg() const noexcept {
        return static_cast<SonicReg>((word.v >> 4) % kSonicRegisters);
    }

    [[nodiscard]] constexpr SonicWord data() const noexcept { return SonicQuad::of(word).words[1]; }

    [[nodiscard]] constexpr SonicWord seen() const noexcept { return SonicQuad::of(word).words[2]; }
};

}
