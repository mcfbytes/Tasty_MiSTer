// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/reg_field.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/types.h"

namespace mister::svc::video::adv7513 {

class Adv7513Bus;

enum class SpareSlot : std::uint8_t { Vrr, Hdr };

inline constexpr hal::RegField<std::uint8_t> kSpareEnableVrr{.lsb = 0, .mask = 0x01};
inline constexpr hal::RegField<std::uint8_t> kSpareEnableHdr{.lsb = 1, .mask = 0x01};
inline constexpr os::I2cReg kSpareFirstVrr{0xC0};
inline constexpr os::I2cReg kSpareFirstHdr{0xE0};

[[nodiscard]] constexpr std::uint8_t spare_mask(SpareSlot s) noexcept {
    return (s == SpareSlot::Vrr ? kSpareEnableVrr : kSpareEnableHdr).word_mask();
}

[[nodiscard]] constexpr os::I2cReg spare_first_reg(SpareSlot s) noexcept {
    return s == SpareSlot::Vrr ? kSpareFirstVrr : kSpareFirstHdr;
}

class SparePacket {
public:
    static constexpr std::size_t kMaxBytes = 30;

    [[nodiscard]] static constexpr std::optional<SparePacket> of(
        std::span<const std::uint8_t> image
    ) noexcept {
        if (image.size() > kMaxBytes)
            return std::nullopt;
        SparePacket p{};
        std::ranges::copy(image, p.b_.begin());
        p.length_ = infra::ByteCount::of(image.size());
        return p;
    }

    [[nodiscard]] std::span<const std::uint8_t> bytes() const noexcept {
        return length_.first_in(std::span<const std::uint8_t>{b_});
    }

    friend bool operator==(const SparePacket&, const SparePacket&) = default;

private:
    std::array<std::uint8_t, kMaxBytes> b_{};
    infra::ByteCount length_{};
};

[[nodiscard]] Ex<void> send_spare(
    Adv7513Bus& bus,
    SpareSlot slot,
    const std::optional<SparePacket>& packet
);

}
