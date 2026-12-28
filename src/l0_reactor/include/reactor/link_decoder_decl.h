// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "reactor/cause_set.h"
#include "reactor/link_decoder.h"
#include "reactor/service_slot.h"

namespace mister::reactor {

enum class RoundClaim : std::uint8_t { Never, Always, OnWork };

inline constexpr std::chrono::milliseconds kEveryRound{0};

struct LinkDecoderDecl {
    const char* name;
    Cause cause;
    const ILinkDecoder* impl;
    std::chrono::milliseconds period;
    RoundClaim round_claim;
};

class UnusedLinkDecoder final : public ILinkDecoder {
public:
    constexpr UnusedLinkDecoder() noexcept = default;

    void service(CoreState&, IWireToken&) const override {}
};

inline constexpr UnusedLinkDecoder kUnusedLinkDecoder{};

class BoundRow {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr BoundRow() noexcept = default;

    consteval static BoundRow of(const LinkDecoderDecl& d) noexcept {
        if (!valid(d))
            invalid();
        return BoundRow{d.name, d.cause, d.impl, d.period, d.round_claim};
    }

    [[nodiscard]] static Ex<BoundRow> make(
        const LinkDecoderDecl& d,
        std::uint32_t detail
    ) noexcept {
        if (!valid(d))
            return std::unexpected(Error{Errc::core_load, ERR_SITE(), detail});
        return BoundRow{d.name, d.cause, d.impl, d.period, d.round_claim};
    }

    [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

    [[nodiscard]] constexpr Cause cause() const noexcept { return cause_; }

    [[nodiscard]] constexpr const ILinkDecoder* impl() const noexcept { return impl_; }

    [[nodiscard]] constexpr std::chrono::milliseconds period() const noexcept { return period_; }

    [[nodiscard]] constexpr RoundClaim round_claim() const noexcept { return round_claim_; }

private:
    constexpr BoundRow(
        const char* name,
        Cause cause,
        const ILinkDecoder* impl,
        std::chrono::milliseconds period,
        RoundClaim claim
    ) noexcept
        : name_(name),
          cause_(cause),
          impl_(impl),
          period_(period),
          round_claim_(claim) {}

    [[nodiscard]] static constexpr bool valid(const LinkDecoderDecl& d) noexcept {
        return d.name != nullptr
            && d.impl != nullptr
            && d.period.count() >= 0
            && !(d.round_claim == RoundClaim::Always && d.period == kEveryRound);
    }

    [[noreturn]] static void invalid() noexcept {
        fatal(Error{Errc::core_load, ERR_SITE(), 0}, "invalid LinkDecoderDecl row");
    }

    std::string_view name_{};
    Cause cause_ = Cause::None;
    const ILinkDecoder* impl_ = &kUnusedLinkDecoder;
    std::chrono::milliseconds period_{};
    RoundClaim round_claim_ = RoundClaim::Never;
};

class ServiceTable {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr ServiceTable() noexcept = default;

    template <std::size_t N>
    consteval static ServiceTable of(const LinkDecoderDecl (&rows)[N]) noexcept {
        static_assert(N <= infra::kMaxServices, "a census table holds at most kMaxServices rows");
        ServiceTable t{};
        for (std::size_t i = 0; i < N; ++i) {
            t.rows_[ServiceSlot::saturating(i)] = BoundRow::of(rows[i]);
        }
        t.count_ = N;
        return t;
    }

    [[nodiscard]] static Ex<ServiceTable> build(std::span<const LinkDecoderDecl> rows) noexcept {
        if (rows.size() > infra::kMaxServices) {
            return std::unexpected(
                Error{Errc::slot_range, ERR_SITE(), static_cast<std::uint32_t>(rows.size())}
            );
        }
        ServiceTable t{};
        for (std::size_t i = 0; i < rows.size(); ++i) {
            auto row = BoundRow::make(rows[i], static_cast<std::uint32_t>(i));
            if (!row)
                return std::unexpected(row.error());
            t.rows_[ServiceSlot::saturating(i)] = *row;
        }
        t.count_ = rows.size();
        return t;
    }

    [[nodiscard]] constexpr std::size_t size() const noexcept { return count_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return count_ == 0; }

    [[nodiscard]] constexpr ServiceSlot live_end() const noexcept {
        return ServiceSlot::saturating(count_);
    }

    [[nodiscard]] constexpr const BoundRow& operator[](ServiceSlot row) const noexcept {
        return rows_[row];
    }

private:
    infra::IndexedArray<BoundRow, infra::kMaxServices, ServiceSlot> rows_{};
    std::size_t count_ = 0;
};

}
