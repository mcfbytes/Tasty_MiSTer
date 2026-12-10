// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "cores/st/st_sysctrl.h"
#include "hal/link_halves.h"
#include "infra/endian.h"
#include "proto/status_word.h"

namespace mister::cores::st::st_ctrl {

struct ExtWord {

    struct Bit {
        std::uint32_t v = 0;
        friend constexpr bool operator==(Bit, Bit) = default;
    };

    std::uint32_t v = 0;

    inline static constexpr Bit kCrop216{::mister::cores::st::st_ctrl::kExtCrop216};

    constexpr void store_le(std::span<std::byte, 4> dst) const noexcept {
        infra::store_le<std::uint32_t>(dst, v);
    }

    [[nodiscard]] static constexpr ExtWord load_le(std::span<const std::byte, 4> src) noexcept {
        return ExtWord{infra::load_le<std::uint32_t>(src)};
    }

    [[nodiscard]] constexpr hal::LinkHalves wire_halves() const noexcept {
        return hal::LinkHalves::of(v);
    }

    [[nodiscard]] constexpr proto::StatusWord status_word() const noexcept {
        return proto::StatusWord::of(wire_halves());
    }

    [[nodiscard]] static constexpr ExtWord of(const proto::StatusWord& w) noexcept {
        return hal::LinkHalves{.low = w.words[0], .high = w.words[1]}.joined([](std::uint32_t d) {
            return ExtWord{d};
        });
    }

    [[nodiscard]] constexpr bool has(Bit b) const noexcept { return (v & b.v) != 0; }

    [[nodiscard]] constexpr ExtWord with(Bit b) const noexcept { return ExtWord{v | b.v}; }

    [[nodiscard]] constexpr ExtWord without(Bit b) const noexcept { return ExtWord{v & ~b.v}; }

    friend constexpr bool operator==(ExtWord, ExtWord) = default;
};

}
