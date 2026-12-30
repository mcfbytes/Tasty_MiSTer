// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "infra/endian.h"
#include "infra/fnv1a_32.h"

namespace mister::svc {

struct NicHostSeed {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr NicHostSeed of_name(std::string_view host) noexcept {
        return NicHostSeed{infra::fnv1a_32(host)};
    }

    [[nodiscard]] constexpr NicHostSeed folded(NicHostSeed other) const noexcept {
        return NicHostSeed{v ^ other.v};
    }

    constexpr void store_be(std::span<std::byte, sizeof(std::uint32_t)> out) const noexcept {
        infra::store_be<std::uint32_t>(out, v);
    }

    friend constexpr bool operator==(NicHostSeed, NicHostSeed) = default;
};

static_assert(NicHostSeed::of_name("a") == NicHostSeed{0xe40c292cu});

}
