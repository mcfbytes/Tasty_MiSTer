// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>

#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/coworker.h"

namespace mister::fw {

using UiSlot = infra::OptRef<xthread::ICoworker>;
using UiSlots = std::array<UiSlot, 14>;

template <class Member>
concept MaybeCoworker = requires(Member& m) {
    static_cast<bool>(m);
    { *m } -> std::convertible_to<xthread::ICoworker&>;
};

[[nodiscard]] inline UiSlot slot_of(xthread::ICoworker& body) noexcept {
    return UiSlot{body};
}

template <MaybeCoworker Member>
[[nodiscard]] UiSlot slot_of(Member& member) noexcept {
    return member ? UiSlot{*member} : UiSlot{};
}

template <class R>
[[nodiscard]] UiSlots ui_slots_of(R& r) noexcept {
    return UiSlots{
        slot_of(r.mgl),
        slot_of(r.video),
        slot_of(r.launcher),
        slot_of(r.terminal),
        slot_of(r.shots),
        slot_of(r.replay),
        slot_of(r.recorder),
        slot_of(r.save_state),
        slot_of(r.card_writes),
        slot_of(r.game_id),
        slot_of(r.mt32),
        slot_of(r.cd_notices),
        slot_of(r.api),
        slot_of(r.owner)
    };
}

inline void ui_serve(const UiSlots& slots) noexcept {
    for (const UiSlot body : slots)
        if (body)
            body->serve();
}

inline void ui_pause(const UiSlots& slots) noexcept {
    for (auto it = slots.rbegin(); it != slots.rend(); ++it)
        if (*it)
            (*it)->on_pause();
}

inline void ui_resume(const UiSlots& slots) noexcept {
    for (const UiSlot body : slots)
        if (body)
            body->on_resume();
}

inline void ui_stop(const UiSlots& slots) noexcept {
    for (const UiSlot body : slots)
        if (body)
            body->on_stop();
}

}
