// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cores/mac/sonic_quad.h"
#include "cores/mac/sonic_ring.h"
#include "cores/mac/sonic_word.h"
#include "infra/seat.h"
#include "svc/nic_slot_word.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

struct SonicRaiseSeq {

    static constexpr std::uint16_t kOldest = 0x3000;

    std::uint16_t v = 0;

    [[nodiscard]] static constexpr SonicRaiseSeq of(svc::NicSlotWord w) noexcept {
        return SonicRaiseSeq{static_cast<std::uint16_t>(w.v)};
    }

    [[nodiscard]] static constexpr SonicRaiseSeq of(SonicWord w) noexcept {
        return SonicRaiseSeq{w.v};
    }

    [[nodiscard]] constexpr SonicRaiseSeq next() const noexcept {
        return SonicRaiseSeq{static_cast<std::uint16_t>(v + 1u)};
    }

    [[nodiscard]] constexpr bool not_before(SonicRaiseSeq o) const noexcept {
        return static_cast<std::uint16_t>(v - o.v) < 0x8000u;
    }

    [[nodiscard]] constexpr SonicRaiseSeq aged(SonicRaiseSeq newest) const noexcept {
        const auto behind = static_cast<std::uint16_t>(newest.v - v);
        return behind > kOldest ? SonicRaiseSeq{static_cast<std::uint16_t>(newest.v - kOldest)}
                                : *this;
    }

    friend constexpr bool operator==(SonicRaiseSeq, SonicRaiseSeq) = default;
};

struct QuadraRaise {
    SonicRaiseSeq seq{};
    SonicWord causes{};
    SonicRingIndex applied{};

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept {
        return SonicQuad{
            .words = {{SonicWord{seq.v}, causes, SonicWord{}, applied.low_word()}}
        }.word();
    }
};

class QuadraEtherRaise {
    TASTY_SEAT_RESIDENT(Nic);

public:
    explicit QuadraEtherRaise(svc::INicWindow& window) noexcept : window_(window) {}

    QuadraEtherRaise(const QuadraEtherRaise&) = delete;
    QuadraEtherRaise& operator=(const QuadraEtherRaise&) = delete;

    void restart() noexcept;

    void post(SonicWord raised, SonicRingIndex applied) noexcept;

    [[nodiscard]] SonicWord qualify(SonicWord raised, SonicWord data, SonicRaiseSeq seen) noexcept;

private:
    static constexpr std::size_t kCauses = 15;

    svc::INicWindow& window_;
    SonicRaiseSeq seq_{};
    SonicWord unposted_{};
    std::array<SonicRaiseSeq, kCauses> carried_{};
};

}
