// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/joycon_pairs.h"

#include <algorithm>
#include <cstddef>

#include "infra/indexed_array.h"
#include "input_rules.h"
#include "svc/input/player_slots.h"

namespace mister::svc::input {

namespace {

constexpr std::string_view kNumberLed = ":combo";

constexpr std::string_view kJoinedId = "057e_2009";

[[nodiscard]] LedLevel number_at(const std::optional<LedPath>& leds) noexcept {
    return leds ? leds->get(kNumberLed).value_or(LedLevel{}) : LedLevel{};
}

void join_half(DeviceFacts& half, DeviceSlot mate, LedLevel number) {
    half.id.id = kJoinedId;
    half.id.merge_id = std::string(kJoinedId) + "/pair/" + std::string(number.text().view());
    half.id.unique_hash = rules::str_hash(half.id.merge_id);
    half.joycon_mate = mate;
}

}

std::vector<JoyConPair> pair_joycons(std::span<const JoyConReading> halves) {
    std::vector<JoyConPair> out;
    std::vector<DeviceSlot> taken;
    for (const JoyConReading& l : halves) {
        if (l.side != JoyConSide::Left || l.number == LedLevel{})
            continue;
        const auto r = std::ranges::find_if(halves, [&](const JoyConReading& h) {
            return h.side == JoyConSide::Right
                && h.number == l.number
                && std::ranges::find(taken, h.slot) == taken.end();
        });
        if (r == halves.end())
            continue;
        taken.push_back(r->slot);
        out.push_back(JoyConPair{l.slot, r->slot, l.number});
    }
    return out;
}

void JoyConPairs::join(std::span<DeviceFacts* const> nodes) {
    std::vector<JoyConReading> read;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const std::optional<JoyConSide> side = joycon_side(nodes[i]->quirk);
        const std::optional<DeviceSlot> slot = DeviceSlot::at(i);
        if (!side || !slot)
            continue;
        read.push_back(
            {*slot,
             *side,
             number_at(LedPath::of({.sys_root = sys_root_, .sysfs = nodes[i]->sysfs}))}
        );
    }
    for (const JoyConPair& p : pair_joycons(read)) {
        join_half(*infra::at_index(nodes, p.left), p.right, p.number);
        join_half(*infra::at_index(nodes, p.right), p.left, p.number);
    }
    halves_.clear();
    for (const JoyConReading& h : read) {
        const DeviceFacts& f = *infra::at_index(nodes, h.slot);
        halves_.push_back(Half{PlayerSlots::hash_of(f.id), h.side, f.sysfs});
    }
}

std::optional<LedPath> JoyConPairs::leds_of_(KeyHash key, JoyConSide side) const noexcept {
    const auto h = std::ranges::find_if(halves_, [&](const Half& half) {
        return half.key == key && half.side == side;
    });
    if (h == halves_.end())
        return std::nullopt;
    return LedPath::of({.sys_root = sys_root_, .sysfs = h->sysfs});
}

std::optional<LedLevel> JoyConPairs::free_number_() const noexcept {

    for (std::optional<LedLevel> number = LedLevel{}.next(); number; number = number->next()) {
        const bool used = std::ranges::any_of(halves_, [&](const Half& h) {
            return number_at(LedPath::of({.sys_root = sys_root_, .sysfs = h.sysfs})) == *number;
        });
        if (!used)
            return number;
    }
    return std::nullopt;
}

void JoyConPairs::answer(const JoyConAsk& ask) const noexcept {
    const std::optional<LedPath> left = leds_of_(ask.left, JoyConSide::Left);
    const std::optional<LedPath> right = leds_of_(ask.right, JoyConSide::Right);
    if (!left || !right)
        return;
    const std::optional<LedLevel> number = ask.hold == JoyConHold::Joined
        ? free_number_()
        : std::optional{LedLevel{}};
    if (!number)
        return;
    (void)left->set(kNumberLed, *number);
    (void)right->set(kNumberLed, *number);
}

}
