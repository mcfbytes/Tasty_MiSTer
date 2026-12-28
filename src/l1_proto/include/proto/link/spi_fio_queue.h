// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "hal/board_fleet.h"
#include "hal/link_timing.h"
#include "infra/prelude.h"
#include "hal/spi_transport.h"
#include "proto/conf_switches.h"
#include "proto/link/download_session.h"
#include "proto/link/link_line.h"
#include "proto/aux_value.h"
#include "proto/fio_tenant.h"
#include "proto/fio_window.h"
#include "proto/reset_terms.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "reactor/tick.h"

namespace mister::proto::link {

class Wire;

class SpiFioQueue final {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::size_t kSlabBytes = 5120;
    static constexpr std::size_t kWindows = 32;
    static constexpr std::size_t kMaxBrackets = 2;
    static constexpr std::size_t kMaxCommandWords = 8;

    static constexpr std::uint32_t kPieceWords = 392;
    static constexpr std::uint32_t kUnbudgeted = std::numeric_limits<std::uint32_t>::max();

    static constexpr std::uint32_t kWindowHeaderWords = 2;
    static constexpr std::uint32_t kDataHeaderWords = 1;

    static constexpr FioWordCount kUploadFramingWords{
        3 * kWindowHeaderWords + 2 + kDataHeaderWords
    };

    struct Bracket {
        WideIoIndex index{};
        std::span<const std::uint8_t> bytes{};
        AuxValue address{};
    };

    struct ActShape {
        WindowCount windows{};
        FileSize bytes{};
        BracketCount brackets{};
    };

    struct Stats {
        infra::Tally acts{};
        infra::Tally windows{};
        infra::Tally words{};
        infra::Tally abandons{};
        infra::Tally wire_faults{};
        infra::Tally busy{};
        infra::Tally oversize{};
        infra::Tally flushes{};
        infra::Tally resets{};
    };

    explicit SpiFioQueue(
        std::uint32_t piece_words = kPieceWords,
        infra::OptRef<IFioTenant> tenant = {}
    ) noexcept;
    SpiFioQueue(const SpiFioQueue&) = delete;
    SpiFioQueue& operator=(const SpiFioQueue&) = delete;

    [[nodiscard]] static constexpr std::size_t windows_for(
        std::size_t bytes,
        std::size_t piece_bytes
    ) noexcept {
        return 3u + (bytes == 0 ? 1u : (bytes + piece_bytes - 1u) / piece_bytes);
    }

    [[nodiscard]] bool fits(ActShape act) const noexcept;

    [[nodiscard]] std::size_t bracket_windows(hal::Width width, std::size_t bytes) const noexcept;

    [[nodiscard]] Ex<void> submit(hal::Width width, std::span<const Bracket> act);

    [[nodiscard]] Ex<void> append(hal::Width width, std::span<const Bracket> act);

    [[nodiscard]] Ex<void> append_command(std::span<const hal::LinkWord> words);

    [[nodiscard]] Ex<FioWordCount> upload(
        Wire& wire,
        WideIoIndex index,
        AuxValue address,
        std::span<std::uint8_t> into
    ) noexcept;

    [[nodiscard]] FioWordCount upload_words(hal::Width width, FileSize bytes) const noexcept;

    [[nodiscard]] FioWordCount drain(Wire& wire, FioWordCount budget_words) noexcept;

    [[nodiscard]] FioWordCount flush(Wire& wire) noexcept;

    void abandon(Wire& wire) noexcept;

    void drop_queued(Wire& wire) noexcept;

    [[nodiscard]] bool take_window(Wire& wire, LinkLine::Window w) noexcept;

    void declare_resets(const ResetTerms& terms) noexcept;

    void before_status(Wire& wire, const StatusWord& sent, const StatusWord& next) noexcept;
    void before_buttons(Wire& wire, ConfSwitches sent, ConfSwitches next) noexcept;
    void before_reset_line(Wire& wire) noexcept;

    [[nodiscard]] bool idle() const noexcept {
        TASTY_SEAT_BODY(SpiFioQueue);
        return head_ == size_;
    }

    [[nodiscard]] Stats stats() const noexcept {
        TASTY_SEAT_BODY(SpiFioQueue);
        return stats_;
    }

    [[nodiscard]] std::uint32_t piece_words() const noexcept { return piece_words_; }

private:
    struct Emitter {
        TASTY_SEAT_RESIDENT(RT);
        using Result = Ex<void>;
        std::span<const std::uint8_t, kSlabBytes> slab;
        WideIoIndex latched{};
        std::optional<DownloadSession> open{};
        [[nodiscard]] Ex<void> on(const FioWindow::Index& i, hal::ISpiTransport& link) noexcept;
        [[nodiscard]] Ex<void> on(const FioWindow::Open& o, hal::ISpiTransport& link) noexcept;
        [[nodiscard]] Ex<void> on(const FioWindow::Data& d, hal::ISpiTransport& link) noexcept;
        [[nodiscard]] Ex<void> on(const FioWindow::Close&, hal::ISpiTransport& link) noexcept;
        [[nodiscard]] Ex<void> on(const FioWindow::IoCommand& c, hal::ISpiTransport& link) noexcept;
        [[nodiscard]] Ex<void> misrouted(const FioWindow&, hal::ISpiTransport& link) noexcept;
    };

    struct Cost {
        TASTY_SEAT_RESIDENT(RT);
        using Result = std::uint32_t;
        hal::Width width;

        std::uint32_t on(const FioWindow::Index&) const noexcept { return kWindowHeaderWords; }

        std::uint32_t on(const FioWindow::Open& o) const noexcept {
            constexpr std::uint32_t kAddressedWords = kWindowHeaderWords + 2;
            return AuxValue::of(o.address).empty() ? kWindowHeaderWords : kAddressedWords;
        }

        std::uint32_t on(const FioWindow::Data& d) const noexcept {
            return kDataHeaderWords + static_cast<std::uint32_t>(hal::words(width, d.len));
        }

        std::uint32_t on(const FioWindow::Close&) const noexcept { return kWindowHeaderWords; }

        std::uint32_t on(const FioWindow::IoCommand& c) const noexcept { return c.words; }

        std::uint32_t misrouted(const FioWindow&) const noexcept {
            TASTY_SEAT_BODY(Cost);
            return 0;
        }
    };

    [[nodiscard]] static std::uint32_t cost_(hal::Width width, const FioWindow& w) noexcept;
    void abandon_(Wire& wire) noexcept;

    void note_act_(LinkLine& line) noexcept;
    void reset_abandon_(Wire& wire) noexcept;

    [[nodiscard]] ActShape shape_of(hal::Width width, std::span<const Bracket> act) const noexcept;

    [[nodiscard]] std::size_t piece_bytes(hal::Width width) const noexcept;
    [[nodiscard]] Ex<void> place_(hal::Width width, std::span<const Bracket> act);
    void restart_if_idle_() noexcept;

    std::uint32_t piece_words_;
    std::array<std::uint8_t, kSlabBytes> slab_{};
    std::array<FioWindow, kWindows> q_{};
    std::size_t head_ = 0;
    std::size_t size_ = 0;
    std::size_t slab_used_ = 0;
    Emitter emit_{std::span<const std::uint8_t, kSlabBytes>(slab_)};
    Stats stats_{};
    ResetTerms terms_ = ResetTerms::framework();
    infra::OptRef<IFioTenant> tenant_{};
};

consteval FioWordCount tightest_round_budget_words() {
    return FioWordCount{hal::min_measured_timing(&hal::LinkTimingValues::round_budget_words)
                            .value_or(SpiFioQueue::kUnbudgeted)};
}

consteval std::uint32_t tightest_load_budget_words() {
    return hal::min_measured_timing(&hal::LinkTimingValues::load_budget_words)
        .value_or(SpiFioQueue::kUnbudgeted);
}

consteval bool load_budget_fits_every_board() {
    return hal::every_measured_timing([](const hal::LinkTimingValues& t) {
        return t.load_budget_words >= t.round_budget_words
            && t.word_ns * t.load_budget_words <= hal::kLoadWire;
    });
}

static_assert(
    load_budget_fits_every_board(),
    "a load round holds a gameplay round, and its wire stays within about 10 ms"
);

consteval bool fio_budget_fits_every_board() {
    return hal::every_measured_timing([](const hal::LinkTimingValues& t) {
        return 1 + SpiFioQueue::kPieceWords <= t.round_budget_words
            && t.round_cost(t.round_budget_words) < std::chrono::nanoseconds{reactor::kTickNs};
    });
}

static_assert(
    fio_budget_fits_every_board(),
    "every Data window fits one round, and a budgeted round stays under 1 ms"
);

}
