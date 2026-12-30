// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/mac/quadra_ether_window.h"
#include "cores/mac/guest_address.h"
#include "cores/mac/sonic_bus.h"
#include "cores/mac/sonic_dma_seq.h"
#include "cores/mac/sonic_ring.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"
#include "svc/nic_port.h"
#include "svc/nic_slot_word.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

struct QuadraDmaOp {
    SonicDmaDirection direction = SonicDmaDirection::FromGuest;
    GuestAddress at{};
    infra::ByteCount bytes{};

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept {
        return svc::NicSlotWord{
            (std::uint64_t{at.v} << 32)
            | (std::uint64_t{bytes.v} << 16)
            | static_cast<std::uint8_t>(direction)
        };
    }

    [[nodiscard]] constexpr infra::ByteCount span() const noexcept {
        return infra::ByteCount{(at.longword_lead().v + bytes.v + 3u) & ~std::size_t{3}};
    }

    [[nodiscard]] constexpr bool fits() const noexcept {
        return !bytes.empty()
            && at < QuadraEtherWindow::kRamTop
            && bytes <= at.below(QuadraEtherWindow::kRamTop)
            && span() <= QuadraEtherWindow::kTransferBytes;
    }
};

struct QuadraDmaCommand {
    SonicDmaSeq seq{};
    std::span<const QuadraDmaOp> list{};

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept {
        return svc::NicSlotWord{(std::uint64_t{list.size()} << 8) | seq.v};
    }
};

class QuadraEtherDma final : public ISonicBus {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr std::chrono::microseconds kSpin{1500};
    static constexpr std::chrono::microseconds kNap{50};
    static constexpr std::chrono::milliseconds kGiveUp{250};

    static constexpr std::chrono::milliseconds kForget{2000};

    static constexpr infra::ByteCount kAhead{256};

    QuadraEtherDma(svc::INicWindow& window, svc::INicPort& port, const os::IClock& clock) noexcept
        : window_(window),
          ring_(window, QuadraEtherWindow::kRingPlace),
          port_(port),
          clock_(clock) {}

    QuadraEtherDma(const QuadraEtherDma&) = delete;
    QuadraEtherDma& operator=(const QuadraEtherDma&) = delete;

    void restart() noexcept;

    void forget() noexcept;

    void flush() noexcept {
        TASTY_SEAT_BODY(QuadraEtherDma);
        (void)run_();
    }

    void begin() noexcept override {
        TASTY_SEAT_BODY(QuadraEtherDma);
        ahead_bytes_ = {};
    }

    [[nodiscard]] bool read(GuestAddress at, std::span<std::byte> out) noexcept override;
    [[nodiscard]] bool read_descriptor(GuestAddress at, std::span<std::byte> out) noexcept override;

    [[nodiscard]] bool write(GuestAddress at, std::span<const std::byte> data) noexcept override;
    void send(std::span<const std::byte> frame) noexcept override;

    [[nodiscard]] SonicRing& ring() noexcept { return ring_; }

    [[nodiscard]] infra::Tally take_sent() noexcept;

private:
    using Instant = os::RawMonotonicClock::time_point;

    [[nodiscard]] std::optional<infra::ByteOffset> enqueue_(const QuadraDmaOp& op) noexcept;
    [[nodiscard]] bool fetch_(const QuadraDmaOp& op, std::span<std::byte> out) noexcept;
    [[nodiscard]] bool from_ahead_(GuestAddress at, std::span<std::byte> out) const noexcept;
    [[nodiscard]] bool run_() noexcept;

    [[nodiscard]] bool idle_() noexcept;
    void drop_list_() noexcept;

    svc::INicWindow& window_;
    SonicRing ring_;
    svc::INicPort& port_;
    const os::IClock& clock_;
    std::array<QuadraDmaOp, QuadraEtherWindow::kMostOps> ops_{};
    std::size_t listed_ = 0;
    infra::ByteCount filled_{};
    SonicDmaSeq seq_{};
    std::optional<Instant> owed_{};
    std::array<std::byte, kAhead.v> ahead_{};
    GuestAddress ahead_at_{};
    infra::ByteCount ahead_bytes_{};
    infra::Tally sent_{};
};

}
