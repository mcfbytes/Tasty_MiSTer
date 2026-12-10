// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

#include "hal/reg_field.h"
#include "infra/decimal_text.h"
#include "infra/endian.h"
#include "os/types.h"
#include "svc/video/adv7513_reg_write.h"

namespace mister::svc::video {

struct CecLength {
    std::uint8_t v = 0;
    static const CecLength kMax;
    static const CecLength kHeaderAndOpcode;
    static constexpr hal::RegField<std::uint8_t> kRegister{.lsb = 0, .mask = 0x1F};

    [[nodiscard]] static constexpr std::optional<CecLength> of(std::uint8_t reg) noexcept {
        const CecLength n{kRegister.get(reg)};
        if (n.v < 1 || n.v > kMax.v)
            return std::nullopt;
        return n;
    }

    template <std::size_t N>
    [[nodiscard]] constexpr std::span<std::uint8_t> payload_of(
        std::array<std::uint8_t, N>& data
    ) const noexcept {
        static_assert(N + kHeaderAndOpcode.v >= kMax.v, "the data field holds every payload");
        return std::span<std::uint8_t>{data}.first(payload_bytes_());
    }

    template <std::size_t N>
    [[nodiscard]] constexpr std::span<const std::uint8_t> payload_of(
        const std::array<std::uint8_t, N>& data
    ) const noexcept {
        static_assert(N + kHeaderAndOpcode.v >= kMax.v, "the data field holds every payload");
        return std::span<const std::uint8_t>{data}.first(payload_bytes_());
    }

    [[nodiscard]] static constexpr CecLength with_payload(std::size_t payload) noexcept {
        return CecLength{static_cast<std::uint8_t>(kHeaderAndOpcode.v + payload)};
    }

    [[nodiscard]] static constexpr CecLength header_only() noexcept { return CecLength{1}; }

    [[nodiscard]] constexpr adv7513::RegWrite written_to(os::I2cReg reg) const noexcept {
        return adv7513::RegWrite{reg, v};
    }

    [[nodiscard]] constexpr bool has_opcode() const noexcept { return v >= kHeaderAndOpcode.v; }

    friend constexpr bool operator==(CecLength, CecLength) = default;

private:
    [[nodiscard]] constexpr std::size_t payload_bytes_() const noexcept {
        return v > kHeaderAndOpcode.v ? std::size_t{v} - kHeaderAndOpcode.v : std::size_t{0};
    }
};

inline constexpr CecLength CecLength::kMax{16};
inline constexpr CecLength CecLength::kHeaderAndOpcode{2};
static_assert(sizeof(CecLength) == 1, "the length field is one byte");
static_assert(
    !CecLength::of(0).has_value() && CecLength::of(1).has_value(),
    "a CEC frame holds at least its header"
);

struct CecLogicalAddress {

    static constexpr hal::RegField<std::uint8_t> kNibble{.lsb = 0, .mask = 0x0F};
    std::uint8_t v = kNibble.mask;

    [[nodiscard]] static constexpr CecLogicalAddress in(
        hal::RegField<std::uint8_t> f,
        std::uint8_t byte
    ) noexcept {
        return CecLogicalAddress{static_cast<std::uint8_t>(f.get(byte) & kNibble.mask)};
    }

    [[nodiscard]] constexpr std::uint8_t placed_in(
        hal::RegField<std::uint8_t> f,
        std::uint8_t byte
    ) const noexcept {
        return f.set(byte, {v});
    }

    [[nodiscard]] static constexpr CecLogicalAddress broadcast() noexcept { return {}; }

    [[nodiscard]] static constexpr CecLogicalAddress tv() noexcept { return {0}; }

    [[nodiscard]] static constexpr CecLogicalAddress playback1() noexcept {
        return {kPlayback1Nibble};
    }

    [[nodiscard]] static constexpr CecLogicalAddress playback2() noexcept {
        return {kPlayback2Nibble};
    }

    [[nodiscard]] static constexpr CecLogicalAddress playback3() noexcept {
        return {kPlayback3Nibble};
    }

    [[nodiscard]] static constexpr CecLogicalAddress free_use() noexcept {
        return {kFreeUseNibble};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    [[nodiscard]] constexpr adv7513::RegWrite written_to(os::I2cReg reg) const noexcept {
        return adv7513::RegWrite{reg, v};
    }

    friend constexpr bool operator==(CecLogicalAddress, CecLogicalAddress) = default;

private:
    static constexpr std::uint8_t kPlayback1Nibble = 4;
    static constexpr std::uint8_t kPlayback2Nibble = 8;
    static constexpr std::uint8_t kPlayback3Nibble = 11;
    static constexpr std::uint8_t kFreeUseNibble = 14;
};

struct CecClockKhz {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr CecClockKhz mhz12() noexcept { return {kMhz12Word}; }

    [[nodiscard]] static constexpr CecClockKhz mhz50() noexcept { return {kMhz50Word}; }

    [[nodiscard]] constexpr std::uint8_t divider() const noexcept {
        const std::uint32_t base = v < kLowBandBelowWord ? kLowBaseWord
            : v < kMidBandBelowWord                      ? kMidBaseWord
                                                         : kHighBaseWord;
        return static_cast<std::uint8_t>(v / base - 1u);
    }

    [[nodiscard]] constexpr float tick_us() const noexcept {
        constexpr float kNsPerUs = 1000.0f;
        return kNsPerUs * static_cast<float>(divider() + 1u) / static_cast<float>(v);
    }

    [[nodiscard]] constexpr std::uint16_t ticks_in(float period_ns) const noexcept {
        return static_cast<std::uint16_t>(period_ns / tick_us());
    }

    [[nodiscard]] constexpr std::uint8_t count_byte() const noexcept {
        return static_cast<std::uint8_t>(v / kPerCount.v);
    }

    friend constexpr bool operator==(CecClockKhz, CecClockKhz) = default;
    friend constexpr auto operator<=>(CecClockKhz, CecClockKhz) = default;

private:
    static constexpr std::uint32_t kMhz12Word = 12'000;
    static constexpr std::uint32_t kMhz50Word = 50'000;
    static constexpr std::uint32_t kLowBandBelowWord = 45'000;
    static constexpr std::uint32_t kMidBandBelowWord = 60'000;
    static constexpr std::uint32_t kLowBaseWord = 750;
    static constexpr std::uint32_t kMidBaseWord = 1'000;
    static constexpr std::uint32_t kHighBaseWord = 2'000;
    static const CecClockKhz kPerCount;
};

inline constexpr CecClockKhz CecClockKhz::kPerCount{1'714};

struct CecClock {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr std::optional<CecClock> of(float mhz) noexcept {
        constexpr float kTenthsPerMhz = 10.0f;
        constexpr float kRoundHalf = 0.5f;
        if (!(mhz >= 0.0f))
            return std::nullopt;
        const float tenths = mhz * kTenthsPerMhz;
        if (tenths == 0.0f)
            return CecClock{};
        if (tenths < kMin.v || tenths > kMax.v)
            return std::nullopt;
        return CecClock{static_cast<std::uint16_t>(tenths + kRoundHalf)};
    }

    [[nodiscard]] constexpr bool detect() const noexcept { return v == 0; }

    [[nodiscard]] constexpr std::optional<CecClockKhz> khz() const noexcept {
        constexpr std::uint32_t kKhzPerTenth = 100;
        if (detect())
            return std::nullopt;
        return CecClockKhz{std::uint32_t{v} * kKhzPerTenth};
    }

    friend constexpr bool operator==(CecClock, CecClock) = default;

private:
    static const CecClock kMin;
    static const CecClock kMax;
};

inline constexpr CecClock CecClock::kMin{30};
inline constexpr CecClock CecClock::kMax{1000};

struct CecPhysicalAddress {
    std::uint16_t v = std::numeric_limits<std::uint16_t>::max();

    [[nodiscard]] static constexpr CecPhysicalAddress of_wire(
        std::span<const std::uint8_t, sizeof(std::uint16_t)> bytes
    ) noexcept {
        return CecPhysicalAddress{infra::load_be<std::uint16_t>(bytes)};
    }

    [[nodiscard]] static constexpr std::optional<CecPhysicalAddress> of(
        std::span<const std::uint8_t> operands
    ) noexcept {
        if (operands.size() < sizeof(std::uint16_t))
            return std::nullopt;
        return of_wire(operands.first<sizeof(std::uint16_t)>());
    }

    [[nodiscard]] static constexpr CecPhysicalAddress of_wire(
        std::span<const std::byte, sizeof(std::uint16_t)> bytes
    ) noexcept {
        return CecPhysicalAddress{infra::load_be<std::uint16_t>(bytes)};
    }

    [[nodiscard]] static constexpr CecPhysicalAddress none() noexcept { return {}; }

    [[nodiscard]] constexpr bool valid() const noexcept { return *this != none(); }

    [[nodiscard]] constexpr bool is_root() const noexcept { return v == 0; }

    [[nodiscard]] std::array<std::uint8_t, sizeof(std::uint16_t)> wire() const noexcept {
        std::array<std::uint8_t, sizeof(std::uint16_t)> out{};
        infra::store_be<std::uint16_t>(std::span{out}, v);
        return out;
    }

    [[nodiscard]] constexpr CecLogicalAddress playback_address() const noexcept {
        if (v >= kThirdInputWord)
            return CecLogicalAddress::playback3();
        if (v >= kSecondInputWord)
            return CecLogicalAddress::playback2();
        return CecLogicalAddress::playback1();
    }

    friend constexpr bool operator==(CecPhysicalAddress, CecPhysicalAddress) = default;
    friend constexpr auto operator<=>(CecPhysicalAddress, CecPhysicalAddress) = default;

private:
    static constexpr std::uint16_t kSecondInputWord = 0x2000;
    static constexpr std::uint16_t kThirdInputWord = 0x3000;
};

static_assert(sizeof(CecPhysicalAddress) == sizeof(std::uint16_t), "the address is its wire bytes");
static_assert(CecPhysicalAddress::none().playback_address() == CecLogicalAddress::playback3());

}
