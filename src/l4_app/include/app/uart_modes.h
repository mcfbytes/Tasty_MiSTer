// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::app {

enum class UartMode : std::uint8_t {
    None = 0,
    Ppp = 1,
    Console = 2,
    Midi = 3,
    Modem = 4,
    Udp = 5,
    Sni = 6,
};

enum class MidiLinkMode : std::uint8_t {
    FSynth = 0,
    Munt = 1,
    UsbMidi = 2,
    Udp = 3,
    Tcp = 4,
    UdpAlt = 5,
    UsbSer = 6,
};

enum class BaudSpace : std::uint8_t {
    Uart,
    Midi,
    Mlink,
};

enum class MidiLinkGroup : std::uint8_t { Local, Network, Neither };

[[nodiscard]] constexpr UartMode masked_mode(UartMode m) noexcept {
    constexpr std::uint8_t kModeMask = 0x0F;
    return static_cast<UartMode>(static_cast<std::uint8_t>(m) & kModeMask);
}

[[nodiscard]] constexpr UartMode listed_mode(UartMode stored) noexcept {
    const UartMode m = masked_mode(stored);
    return m <= UartMode::Sni ? m : UartMode::None;
}

[[nodiscard]] constexpr MidiLinkMode applied_midilink(MidiLinkMode m, bool usb_ser) noexcept {
    return m == MidiLinkMode::UsbSer && !usb_ser ? MidiLinkMode::Tcp : m;
}

}
