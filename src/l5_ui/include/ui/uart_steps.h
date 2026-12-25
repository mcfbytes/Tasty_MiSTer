// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/uart_modes.h"
#include "ui/types.h"

namespace mister::ui {

[[nodiscard]] constexpr std::string_view uart_mode_name(app::UartMode m) noexcept {
    switch (m) {
        case app::UartMode::None:
            return "None";
        case app::UartMode::Ppp:
            return "PPP";
        case app::UartMode::Console:
            return "Console";
        case app::UartMode::Midi:
            return "MIDI";
        case app::UartMode::Modem:
            return "Modem";
        case app::UartMode::Udp:
            return "UDP";
        case app::UartMode::Sni:
            return "SNI";
    }
    return "None";
}

[[nodiscard]] constexpr app::MidiLinkMode stepped_modem_link(
    app::MidiLinkMode at,
    CycleDir dir
) noexcept {
    using enum app::MidiLinkMode;
    const bool next = dir == CycleDir::Next;
    if (at == Tcp)
        return next ? UdpAlt : UsbSer;
    if (at == UdpAlt)
        return next ? UsbSer : Tcp;
    if (at == UsbSer)
        return next ? Tcp : UdpAlt;
    return next ? Tcp : UsbSer;
}

[[nodiscard]] constexpr app::MidiLinkMode stepped_midi_route(
    app::MidiLinkMode at,
    CycleDir dir,
    bool usb
) noexcept {
    using enum app::MidiLinkMode;
    const bool next = dir == CycleDir::Next;
    if (at == UsbMidi)
        return next ? Udp : FSynth;
    if (at == Udp)
        return !next && usb ? UsbMidi : FSynth;
    if (next && at > Udp)
        return FSynth;
    return next && usb ? UsbMidi : Udp;
}

[[nodiscard]] constexpr app::MidiLinkMode toggled_synth(app::MidiLinkMode at) noexcept {
    return at == app::MidiLinkMode::FSynth ? app::MidiLinkMode::Munt : app::MidiLinkMode::FSynth;
}

}
