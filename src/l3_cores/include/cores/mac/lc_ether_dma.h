// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>

#include "cores/mac/lc_ether_window.h"
#include "cores/mac/guest_address.h"
#include "cores/mac/sonic_bus.h"
#include "cores/mac/sonic_dma_seq.h"
#include "cores/mac/sonic_ring.h"
#include "infra/byte_count.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "svc/nic_port.h"
#include "svc/nic_slot_word.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

struct LcDmaCommand {
    SonicDmaSeq seq{};
    SonicDmaDirection direction = SonicDmaDirection::FromGuest;
    GuestAddress at{};
    infra::ByteCount length{};

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept {
        return svc::NicSlotWord{
            (std::uint64_t{length.v} << 40)
            | (std::uint64_t{at.low_24().v} << 16)
            | (std::uint64_t{static_cast<std::uint8_t>(direction)} << 8)
            | seq.v
        };
    }
};

struct LcDmaStatus {
    svc::NicSlotWord word{};

    [[nodiscard]] constexpr bool done(SonicDmaSeq seq) const noexcept {
        return SonicDmaSeq::of(word) == seq;
    }

    [[nodiscard]] constexpr bool failed() const noexcept { return (word.v & 0x100u) != 0u; }
};

class LcEtherDma final : public ISonicBus {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr infra::ByteCount kMost{0xFFFE};

    static constexpr std::chrono::microseconds kSpin{1500};
    static constexpr std::chrono::microseconds kNap{50};
    static constexpr std::chrono::milliseconds kGiveUp{250};

    LcEtherDma(svc::INicWindow& window, svc::INicPort& port, const os::IClock& clock) noexcept
        : window_(window),
          ring_(window, LcEtherWindow::kRingPlace),
          port_(port),
          clock_(clock) {}

    LcEtherDma(const LcEtherDma&) = delete;
    LcEtherDma& operator=(const LcEtherDma&) = delete;

    void restart(svc::GuestAddressBits addresses) noexcept;

    void begin_pass() noexcept { stalled_ = false; }

    void begin() noexcept override { TASTY_SEAT_BODY(LcEtherDma); }

    [[nodiscard]] bool read(GuestAddress at, std::span<std::byte> out) noexcept override;

    [[nodiscard]] bool read_descriptor(
        GuestAddress at,
        std::span<std::byte> out
    ) noexcept override {
        TASTY_SEAT_BODY(LcEtherDma);
        return read(at, out);
    }

    [[nodiscard]] bool write(GuestAddress at, std::span<const std::byte> data) noexcept override;
    void send(std::span<const std::byte> frame) noexcept override;

    [[nodiscard]] SonicRing& ring() noexcept { return ring_; }

    [[nodiscard]] infra::Tally take_sent() noexcept;

private:
    struct Cover {
        GuestAddress base{};
        infra::ByteCount lead{};
        infra::ByteCount length{};

        [[nodiscard]] static constexpr Cover of(GuestAddress at, std::size_t size) noexcept {
            const infra::ByteCount lead = at.odd_lead();
            return Cover{
                .base = at.even(),
                .lead = lead,
                .length = infra::ByteCount{(lead.size() + size + 1u) & ~std::size_t{1}}
            };
        }
    };

    [[nodiscard]] bool reaches_(GuestAddress at) const noexcept;
    [[nodiscard]] bool run_(const Cover& cover, SonicDmaDirection direction) noexcept;

    svc::INicWindow& window_;
    SonicRing ring_;
    svc::INicPort& port_;
    const os::IClock& clock_;
    SonicDmaSeq seq_{};
    svc::GuestAddressBits addresses_ = svc::GuestAddressBits::Bits24;
    infra::Tally sent_{};
    bool stalled_ = false;
};

}
