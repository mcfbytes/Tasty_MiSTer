// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "cores/mac/guest_address.h"
#include "cores/mac/sonic_bus.h"
#include "cores/mac/sonic_cam_slot.h"
#include "cores/mac/sonic_registers.h"
#include "cores/mac/sonic_word.h"
#include "infra/byte_count.h"
#include "infra/indexed_array.h"
#include "infra/seat.h"
#include "svc/nic_card_setup.h"
#include "svc/nic_mac.h"

namespace mister::cores::mac {

enum class SonicAcknowledge : std::uint8_t {
    Shown,
    InFabric,
};

class SonicChip {
    TASTY_SEAT_RESIDENT(Nic);

public:
    enum class Receipt : std::uint8_t { Taken, Ignored, NoRoom };

    static constexpr std::size_t kFrameMax = 1518;
    static constexpr std::size_t kTransmitBuffer = 1520;
    static constexpr std::size_t kReceiveBuffer = 1524;

    static constexpr int kChainBudget = 8;
    static constexpr std::size_t kSeenMax = 64;

    static constexpr std::chrono::microseconds kRedeliverWithin{20'000};

    explicit SonicChip(ISonicBus& bus, SonicAcknowledge rule = SonicAcknowledge::Shown) noexcept
        : bus_(bus),
          rule_(rule) {}

    SonicChip(const SonicChip&) = delete;
    SonicChip& operator=(const SonicChip&) = delete;

    void power_on(svc::GuestAddressBits addresses) noexcept;

    void reset() noexcept;

    void write(SonicReg reg, SonicWord data) noexcept;

    [[nodiscard]] const SonicShadows& shadows() noexcept;
    [[nodiscard]] bool int_line() const noexcept;

    [[nodiscard]] SonicWord take_raised() noexcept {
        TASTY_SEAT_BODY(SonicChip);
        return std::exchange(raised_, {});
    }

    [[nodiscard]] SonicWord read(SonicReg reg) const noexcept { return regs_[reg]; }

    [[nodiscard]] Receipt receive(std::span<const std::byte> frame) noexcept;

    void continue_transmit() noexcept;
    [[nodiscard]] bool transmitting() const noexcept;

    void tick(std::chrono::microseconds elapsed) noexcept;

private:
    enum class Rra : std::uint8_t { Command, Refill };
    template <std::size_t N>
    using Words = std::array<SonicWord, N>;

    void command_(SonicWord asked) noexcept;
    void acknowledge_(SonicWord data) noexcept;

    void redeliver_(
        SonicWord acked,
        SonicWord cause,
        std::optional<std::chrono::microseconds>& stamp
    ) noexcept;

    void raise_(SonicWord causes) noexcept {
        regs_.set_bits(SonicReg::Isr, causes);
        raised_ = raised_.with(causes);
    }

    void read_rra_(Rra why) noexcept;
    void load_cam_() noexcept;
    [[nodiscard]] bool accepts_(std::span<const std::byte> frame) noexcept;
    void transmit_chain_() noexcept;

    [[nodiscard]] bool revisited_(GuestAddress at) noexcept;

    void park_(SonicWord at) noexcept;
    void complete_() noexcept;

    [[nodiscard]] infra::ByteCount stride_() const noexcept;

    [[nodiscard]] infra::ByteCount words_(std::size_t n) const noexcept {
        return infra::ByteCount{n * stride_().v};
    }

    [[nodiscard]] GuestAddress address_(SonicReg high, SonicReg low) const noexcept {
        return GuestAddress::of(regs_[high], regs_[low], addresses_);
    }

    [[nodiscard]] GuestAddress descriptor_(SonicReg upper, SonicReg at) const noexcept {
        return address_(upper, at).even();
    }

    template <std::size_t N>
    [[nodiscard]] bool read_words_(GuestAddress at, Words<N>& out) noexcept;
    template <std::size_t N>
    [[nodiscard]] bool write_words_(GuestAddress at, const Words<N>& words) noexcept;

    ISonicBus& bus_;
    const SonicAcknowledge rule_;
    SonicRegisterFile regs_{};
    infra::IndexedArray<svc::MacAddress, SonicCamSlot::kCount, SonicCamSlot> cam_{};
    SonicWord isr_seen_{};
    SonicWord raised_{};
    svc::GuestAddressBits addresses_ = svc::GuestAddressBits::Bits24;

    std::chrono::microseconds model_{1000};
    std::optional<std::chrono::microseconds> pktrx_at_{};
    std::optional<std::chrono::microseconds> txdn_at_{};
    std::array<GuestAddress, kSeenMax> seen_{};
    std::size_t seen_count_ = 0;
};

template <std::size_t N>
bool SonicChip::read_words_(GuestAddress at, Words<N>& out) noexcept {
    const std::size_t stride = stride_().v;
    const std::size_t lead = stride - sizeof(std::uint16_t);
    std::array<std::byte, N * 4> bytes{};
    if (!bus_.read_descriptor(at, std::span(bytes).first(N * stride)))
        return false;
    for (std::size_t i = 0; i < N; ++i)
        out[i] = SonicWord::of_be(std::span(bytes).subspan(i * stride + lead).template first<2>());
    return true;
}

template <std::size_t N>
bool SonicChip::write_words_(GuestAddress at, const Words<N>& words) noexcept {
    const std::size_t stride = stride_().v;
    const std::size_t lead = stride - sizeof(std::uint16_t);
    std::array<std::byte, N * 4> bytes{};
    for (std::size_t i = 0; i < N; ++i)
        words[i].store_be(std::span(bytes).subspan(i * stride + lead).template first<2>());
    return bus_.write(at, std::span<const std::byte>(bytes).first(N * stride));
}

}
