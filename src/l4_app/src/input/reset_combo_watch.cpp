// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/reset_combo_watch.h"

#include <linux/input-event-codes.h>

#include <array>
#include <cstddef>

#include "svc/input/input_device.h"

namespace mister::app::input {

namespace {

using ChordKey = ResetComboWatch::ChordKey;
using Chord = ResetComboWatch::Chord;

struct ChordCode {
    svc::EvdevCode code;
    ChordKey key;
};

inline constexpr auto kChordCodes = std::to_array<ChordCode>({
    {svc::EvdevCode{KEY_LEFTCTRL}, ChordKey::LeftCtrl},
    {svc::EvdevCode{KEY_LEFTSHIFT}, ChordKey::LeftShift},
    {svc::EvdevCode{KEY_LEFTALT}, ChordKey::LeftAlt},
    {svc::EvdevCode{KEY_LEFTMETA}, ChordKey::LeftGui},
    {svc::EvdevCode{KEY_RIGHTCTRL}, ChordKey::RightCtrl},
    {svc::EvdevCode{KEY_RIGHTSHIFT}, ChordKey::RightShift},
    {svc::EvdevCode{KEY_RIGHTALT}, ChordKey::RightAlt},
    {svc::EvdevCode{KEY_RIGHTMETA}, ChordKey::RightGui},
    {svc::EvdevCode{KEY_DELETE}, ChordKey::Delete},
});

[[nodiscard]] constexpr std::optional<ChordKey> chord_key_of(svc::EvdevCode code) noexcept {
    for (const ChordCode& row : kChordCodes) {
        if (row.code == code)
            return row.key;
    }
    return std::nullopt;
}

inline constexpr Chord kCtrlAltRightAlt = Chord::of(
    {ChordKey::LeftCtrl, ChordKey::LeftAlt, ChordKey::RightAlt}
);
inline constexpr Chord kCtrlWinRightWin = Chord::of(
    {ChordKey::LeftCtrl, ChordKey::LeftGui, ChordKey::RightGui}
);
inline constexpr Chord kCtrlAltDel = Chord::of(
    {ChordKey::LeftCtrl, ChordKey::LeftAlt, ChordKey::Delete}
);

}

ResetComboWatch::Chord ResetComboWatch::chord_for(
    svc::input::ResetCombo combo,
    bool keyrah
) noexcept {
    switch (combo) {
        case svc::input::ResetCombo::CtrlAltRightAlt:
            return keyrah ? kCtrlWinRightWin : kCtrlAltRightAlt;
        case svc::input::ResetCombo::CtrlWinRightWin:
            return kCtrlWinRightWin;
        case svc::input::ResetCombo::CtrlAltDel:
            return kCtrlAltDel;
        case svc::input::ResetCombo::KeyrahFirst:
            return kCtrlAltRightAlt;
    }
    return kCtrlAltRightAlt;
}

std::optional<RawKeyEdge> ResetComboWatch::on_report(const svc::input::InputDevice& d) noexcept {
    const svc::input::KeyEventBatch& keys = d.report().keys;
    if (keys.empty())
        return std::nullopt;
    const Chord want = chord_for(rules_.reset_combo, d.engines().keys.keyrah());
    std::optional<RawKeyEdge> out{};
    for (std::size_t i = 0; i < keys.count(); ++i) {
        const svc::input::KeyEvent e = keys.at(i);
        if (!e.code.is_key())
            continue;
        const std::optional<ChordKey> key = chord_key_of(e.code);
        if (key && *key != ChordKey::Delete) {
            if (e.pressed)
                held_.insert(*key);
            else
                held_.remove(*key);
        }
        Chord now = held_;
        if (key == ChordKey::Delete) {
            now.insert(ChordKey::Delete);
            if (e.pressed)
                fired_ = false;
        }
        const bool cold = now.contains(ChordKey::LeftShift);
        now.remove(ChordKey::LeftShift);
        if (!(now == want)) {
            fired_ = false;
            continue;
        }
        if (fired_)
            continue;
        fired_ = true;
        if (!out) {
            out = RawKeyEdge{
                e.code,
                true,
                cold ? KeyIntent::ColdResetCombo : KeyIntent::ResetCombo
            };
        }
    }
    return out;
}

}
