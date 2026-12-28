// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/endian.h"

namespace mister::hal {

struct SdramCfg {
    std::uint16_t v = 0;

    [[nodiscard]] constexpr std::uint16_t cookie() const noexcept {
        return static_cast<std::uint16_t>(kCookiePresent | v);
    }

    [[nodiscard]] constexpr std::array<std::byte, 2> be_bytes() const noexcept {
        std::array<std::byte, 2> out{};
        infra::store_be<std::uint16_t>(std::span{out}, v);
        return out;
    }

    friend constexpr bool operator==(SdramCfg, SdramCfg) = default;

    static constexpr std::uint16_t kCookiePresent = 0x8000;
};

}
