// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/sonic_mailbox.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "cores/mac/sonic_quad.h"

namespace mister::cores::mac {

namespace {

[[nodiscard]] constexpr std::byte reversed(std::byte b) noexcept {
    std::byte out{};
    for (int bit = 0; bit < 8; ++bit)
        out |= ((b >> bit) & std::byte{1}) << (7 - bit);
    return out;
}

static_assert(reversed(std::byte{0x08}) == std::byte{0x10});

}

void store_shadows(
    svc::INicWindow& window,
    infra::ByteOffset at,
    const SonicShadows& regs
) noexcept {
    for (std::size_t n = 0; n < regs.size() / SonicQuad::kWords; ++n) {
        SonicQuad quad{};
        std::ranges::copy(
            std::span(regs).subspan(n * SonicQuad::kWords, SonicQuad::kWords),
            quad.words.begin()
        );
        window.store_slot(mailbox_slot(at, SonicPageSlot{n}), quad.word());
    }
}

svc::NicSlotWord mac_prom(const svc::MacAddress& station) noexcept {
    std::array<std::byte, svc::NicSlotWord::kBytes> prom{};
    std::byte check{};
    for (std::size_t i = 0; i < svc::MacAddress::kBytes; ++i) {
        prom[i] = reversed(station.bytes[i]);
        check ^= prom[i];
    }
    prom[7] = ~check;
    return svc::NicSlotWord::load(prom);
}

}
