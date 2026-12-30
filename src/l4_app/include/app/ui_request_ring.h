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
#include "infra/xthread/park_wake.h"
#include "proto/types.h"

namespace mister::app {

class UiRequestRing {
    TASTY_SEAT_MEDIATOR(Ui, Main);

public:
    static constexpr std::size_t kSlots = 8;
    static constexpr std::size_t kPending = 8;

    static constexpr std::size_t kStarts = 4;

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

    explicit UiRequestRing(xthread::WakeRef<SeatTag::Main> wake) noexcept : ring_(wake) {}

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
            ui_.load_asks.add();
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
            note_({.tag = tag, .which = A::kKind, .row = proto::FileRowId::of(alt.row, alt.index)});
        } else if constexpr (std::is_same_v<A, UiRequest::LoadCore>) {
            ui_.last_core = alt.path;
            note_({.tag = tag, .which = A::kKind, .path = alt.path, .core = true});
        }
        return tag;
    }

    [[nodiscard]] infra::OptRef<const Pending> pending(CorrelationTag tag) const noexcept;
    void forget(CorrelationTag tag) noexcept;

    void forget_through(CorrelationTag tag) noexcept;

    [[nodiscard]] infra::Tally pending_evicted() const noexcept { return ui_.pending_evicted; }

    [[nodiscard]] std::string_view last_load_path() const noexcept { return ui_.last_load.view(); }

    [[nodiscard]] infra::Tally load_asks() const noexcept { return ui_.load_asks; }

    [[nodiscard]] const Pending& last_begun() const noexcept { return ui_.begun; }

    [[nodiscard]] infra::Tally begun() const noexcept { return ui_.begun_count; }

    [[nodiscard]] std::string_view last_core_path() const noexcept { return ui_.last_core.view(); }

    struct PlaylistStart {
        proto::BindGeneration gen{};
        proto::FileRowId row;
        PathText path{};
    };

    void note_start(const PlaylistStart& start) noexcept;
    [[nodiscard]] std::optional<PlaylistStart> take_start() noexcept;

    void core_named_by(std::string_view playlist) noexcept { (void)ui_.last_core.assign(playlist); }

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
        infra::Tally load_asks{};
        std::array<Pending, kPending> pending{};
        infra::Tally pending_evicted{};
        Pending begun{};
        infra::Tally begun_count{};
        PathText last_core{};
        std::array<std::optional<PlaylistStart>, kStarts> starts{};
    };

    xthread::Inbox<UiRequest, kSlots, xthread::EventFdKick, SeatTag::Ui, SeatTag::Main> ring_;

    Ui ui_;

    void note_(const Pending& p) noexcept;
};

inline void UiRequestRing::note_start(const PlaylistStart& start) noexcept {
    for (std::optional<PlaylistStart>& s : ui_.starts) {
        if (s)
            continue;
        s = start;
        return;
    }
}

inline std::optional<UiRequestRing::PlaylistStart> UiRequestRing::take_start() noexcept {
    std::optional<PlaylistStart> first = ui_.starts.front();
    if (!first)
        return first;
    for (std::size_t i = 1; i < ui_.starts.size(); ++i)
        ui_.starts[i - 1] = ui_.starts[i];
    ui_.starts.back().reset();
    return first;
}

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

inline void UiRequestRing::forget_through(CorrelationTag tag) noexcept {
    if (tag == kUncaused)
        return;
    for (Pending& p : ui_.pending)
        if (p.tag != kUncaused && (p.tag == tag || p.tag.minted_before(tag)))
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
        ui_.pending_evicted.add();
    *at = p;
    if (p.game || p.core) {
        ui_.begun = p;
        ui_.begun_count.add();
    }
}

}
