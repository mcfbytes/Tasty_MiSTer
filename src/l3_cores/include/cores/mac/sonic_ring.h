// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "cores/mac/sonic_command.h"
#include "cores/mac/sonic_mailbox.h"
#include "cores/mac/sonic_word.h"
#include "infra/byte_offset.h"
#include "infra/fixed_ring.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/nic_poll.h"
#include "svc/nic_slot_word.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

struct SonicRingIndex {
    static constexpr std::uint32_t kEntries = 256;

    std::uint32_t v = 0;

    [[nodiscard]] static constexpr SonicRingIndex of(svc::NicSlotWord w) noexcept {
        return SonicRingIndex{static_cast<std::uint32_t>(w.v)};
    }

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept { return svc::NicSlotWord{v}; }

    [[nodiscard]] constexpr svc::NicSlotWord with_applied(SonicRingIndex applied) const noexcept {
        return svc::NicSlotWord{(std::uint64_t{applied.v} << 32) | v};
    }

    [[nodiscard]] constexpr SonicWord low_word() const noexcept {
        return SonicWord{static_cast<std::uint16_t>(v)};
    }

    [[nodiscard]] constexpr SonicPageSlot slot() const noexcept {
        return SonicPageSlot{v % kEntries};
    }

    [[nodiscard]] constexpr SonicRingIndex next() const noexcept { return SonicRingIndex{v + 1u}; }

    [[nodiscard]] constexpr bool past(SonicRingIndex head) const noexcept { return v > head.v; }

    [[nodiscard]] constexpr bool lapped_by(SonicRingIndex head) const noexcept {
        return head.v - v > kEntries;
    }

    [[nodiscard]] static constexpr SonicRingIndex oldest_under(SonicRingIndex head) noexcept {
        return SonicRingIndex{head.v - kEntries};
    }

    friend constexpr bool operator==(SonicRingIndex, SonicRingIndex) = default;
};

struct SonicRingPlace {
    enum class Pointers : std::uint8_t { Read, ReadAndApplied };

    infra::ByteOffset write_index{};
    infra::ByteOffset pointers{};
    infra::ByteOffset entries{};
    Pointers kind = Pointers::Read;
};

class SonicRing {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr std::size_t kStash = 1024;

    struct Taken {
        SonicCommand command{};
        SonicRingIndex after{};
    };

    SonicRing(svc::INicWindow& window, const SonicRingPlace& place) noexcept
        : window_(window),
          place_(place) {}

    SonicRing(const SonicRing&) = delete;
    SonicRing& operator=(const SonicRing&) = delete;

    void restart() noexcept;

    void slurp() noexcept;

    [[nodiscard]] std::optional<Taken> next() noexcept { return stash_.pop(); }

    void applied(SonicRingIndex after) noexcept;

    [[nodiscard]] SonicRingIndex applied() const noexcept { return applied_; }

    void publish() noexcept;

    void take_counts(svc::NicPoll& into) noexcept;

private:
    [[nodiscard]] SonicRingIndex written_() const noexcept;

    svc::INicWindow& window_;
    const SonicRingPlace place_;
    SonicRingIndex read_{};
    SonicRingIndex applied_{};
    infra::FixedRing<Taken, kStash> stash_{};
    infra::Tally overruns_{};
    infra::Tally restarts_{};
};

}
