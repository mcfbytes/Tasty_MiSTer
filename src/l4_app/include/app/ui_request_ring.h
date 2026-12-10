// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

#include "app/ui_request.h"
#include "infra/xthread/inbox.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/xthread/polled.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/wake_flag.h"
#include "proto/types.h"

namespace mister::app {

class UiRequestRing {
    TASTY_SEAT_MEDIATOR(Ui, Main);

public:
    static constexpr std::size_t kSlots = 8;
    static constexpr std::size_t kPending = 8;

    struct Pending {
        TASTY_SEAT_RESIDENT(Ui);
        CorrelationTag tag{};
        UiRequest::Kind which{};
        std::optional<proto::FileRowId> row{};
        bool game = false;
        PathText path{};
        bool core = false;
    };

    UiRequestRing() noexcept : ring_(xthread::Polled{}) {}

    explicit UiRequestRing(xthread::WakeFlag& wake) noexcept : ring_(wake) {}

    UiRequestRing(const UiRequestRing&) = delete;
    UiRequestRing& operator=(const UiRequestRing&) = delete;

    template <class A>
        requires infra::AlternativeOf<A, UiRequest>
    [[nodiscard]] CorrelationTag push(const A& alt) noexcept {
        const CorrelationTag tag = ui_.next_tag;
        ui_.next_tag = tag.next();
        if (!ring_.push(infra::make<UiRequest>(alt, UiRequest::Head{tag})))
            return kUncaused;
        if constexpr (std::is_same_v<A, UiRequest::LoadFile>) {
            ui_.last_load = alt.path;
            ++ui_.load_asks;
            note_(
                {.tag = tag,
                 .which = A::kKind,
                 .row = proto::FileRowId::file(alt.index),
                 .game = true,
                 .path = alt.path}
            );
        } else if constexpr (std::is_same_v<A, UiRequest::LoadFileByDigit>) {
            note_(
                {.tag = tag,
                 .which = A::kKind,
                 .row = proto::FileRowId::file(alt.digit.io_index()),
                 .game = true,
                 .path = alt.path}
            );
        } else if constexpr (std::is_same_v<A, UiRequest::MountImage>) {
            note_(
                {.tag = tag,
                 .which = A::kKind,
                 .row = proto::FileRowId::mount(alt.index),
                 .game = true,
                 .path = alt.path}
            );
        } else if constexpr (std::is_same_v<A, UiRequest::UnmountImage>) {
            note_({.tag = tag, .which = A::kKind, .row = proto::FileRowId::mount(alt.index)});
        } else if constexpr (std::is_same_v<A, UiRequest::LoadCore>) {
            ui_.last_core = alt.path;
            note_({.tag = tag, .which = A::kKind, .path = alt.path, .core = true});
        }
        return tag;
    }

    [[nodiscard]] infra::OptRef<const Pending> pending(CorrelationTag tag) const noexcept;
    void forget(CorrelationTag tag) noexcept;

    [[nodiscard]] std::uint32_t pending_evicted() const noexcept { return ui_.pending_evicted; }

    [[nodiscard]] std::string_view last_load_path() const noexcept { return ui_.last_load.view(); }

    [[nodiscard]] std::uint32_t load_asks() const noexcept { return ui_.load_asks; }

    [[nodiscard]] const Pending& last_begun() const noexcept { return ui_.begun; }

    [[nodiscard]] infra::Tally begun() const noexcept { return ui_.begun_count; }

    [[nodiscard]] std::string_view last_core_path() const noexcept { return ui_.last_core.view(); }

    [[nodiscard]] infra::OptRef<const Pending> newest_pending_core(
        CorrelationTag from
    ) const noexcept;
    [[nodiscard]] infra::OptRef<const Pending> newest_pending_game(
        CorrelationTag from
    ) const noexcept;

    [[nodiscard]] std::optional<UiRequest> pop() noexcept { return ring_.pop(); }

    [[nodiscard]] std::size_t size() const noexcept { return ring_.size(); }

private:
    struct Ui {
        CorrelationTag next_tag{1};
        PathText last_load{};
        std::uint32_t load_asks = 0;
        std::array<Pending, kPending> pending{};
        std::uint32_t pending_evicted = 0;
        Pending begun{};
        infra::Tally begun_count{};
        PathText last_core{};
    };

    xthread::Inbox<UiRequest, kSlots> ring_;

    Ui ui_;

    void note_(const Pending& p) noexcept;
};

inline infra::OptRef<const UiRequestRing::Pending> UiRequestRing::pending(
    CorrelationTag tag
) const noexcept {
    if (tag == kUncaused)
        return std::nullopt;
    for (const Pending& p : ui_.pending)
        if (p.tag == tag)
            return infra::OptRef<const Pending>{p};
    return std::nullopt;
}

inline infra::OptRef<const UiRequestRing::Pending> UiRequestRing::newest_pending_core(
    CorrelationTag from
) const noexcept {
    infra::OptRef<const Pending> best{};
    for (const Pending& p : ui_.pending) {
        if (p.tag == kUncaused || !p.core || p.tag.minted_before(from))
            continue;
        if (!best || best->tag.minted_before(p.tag))
            best = infra::OptRef<const Pending>{p};
    }
    return best;
}

inline infra::OptRef<const UiRequestRing::Pending> UiRequestRing::newest_pending_game(
    CorrelationTag from
) const noexcept {
    infra::OptRef<const Pending> best{};
    for (const Pending& p : ui_.pending) {
        if (p.tag == kUncaused || !p.game || p.tag.minted_before(from))
            continue;
        if (!best || best->tag.minted_before(p.tag))
            best = infra::OptRef<const Pending>{p};
    }
    return best;
}

inline void UiRequestRing::forget(CorrelationTag tag) noexcept {
    if (tag == kUncaused)
        return;
    for (Pending& p : ui_.pending)
        if (p.tag == tag)
            p.tag = kUncaused;
}

inline void UiRequestRing::note_(const Pending& p) noexcept {
    Pending* at = &ui_.pending[0];
    for (Pending& e : ui_.pending) {
        if (e.tag == kUncaused) {
            at = &e;
            break;
        }
        if (e.tag.minted_before(at->tag))
            at = &e;
    }
    if (at->tag != kUncaused)
        ++ui_.pending_evicted;
    *at = p;
    if (p.game || p.core) {
        ui_.begun = p;
        ui_.begun_count.add();
    }
}

}
