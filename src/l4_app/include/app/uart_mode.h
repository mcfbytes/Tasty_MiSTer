// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "app/baud_table.h"
#include "app/baud_words.h"
#include "app/uart_binding.h"
#include "app/uart_handoff.h"
#include "app/uart_mode_facts.h"
#include "app/uart_modes.h"
#include "app/uart_persist.h"
#include "cores/types.h"
#include "hal/types.h"
#include "infra/tally.h"
#include "infra/xthread/counter.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/xthread/inbox.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::proto {
class ILinkFrame;
}

namespace mister::app {

inline constexpr std::array<const char*, 2> kMidiLinkRetiredSentinels{
    "/tmp/ML_TCP_ALT",
    "/tmp/ML_SERMIDI",
};

inline constexpr std::array<const char*, 9> kMidiLinkRemovalOrder{
    "/tmp/ML_FSYNTH",
    "/tmp/ML_MUNT",
    "/tmp/ML_UDP",
    "/tmp/ML_USBMIDI",
    "/tmp/ML_UDP_ALT",
    "/tmp/ML_TCP_ALT",
    "/tmp/ML_SERMIDI",
    "/tmp/ML_USBSER",
    "/tmp/ML_TCP",
};

struct CoreNames {
    std::string_view effective;
    std::string_view conf_str;
};

[[nodiscard]] constexpr hal::LinkWord wire_mode(UartMode masked) noexcept {
    return hal::LinkWord{
        static_cast<std::uint16_t>(uart_mode_facts(masked).wire_as.value_or(masked))
    };
}

class UartModeController {
    TASTY_SEAT_RESIDENT(RT);

public:
    using Handoffs = xthread::
        Inbox<UartHandoff, kUartHandoffDepth, xthread::EventFdKick, SeatTag::RT, SeatTag::Ui>;

    explicit UartModeController(infra::OptRef<Handoffs> inbox = {}) noexcept : inbox_(inbox) {}

    [[nodiscard]] Ex<void> set_mode(proto::ILinkFrame& frame, UartMode m);
    void set_midilink(MidiLinkMode ml);

    void bind_identity(CoreNames names) noexcept;

    [[nodiscard]] Ex<void> load_for_core(proto::ILinkFrame& frame, const UartBinding& binding);

    [[nodiscard]] Ex<void> reapply(
        proto::ILinkFrame& frame,
        const UartBinding& binding,
        bool teardown
    );

    void validate_baud(UartMode m, cores::BaudRate baud);

    cores::BaudRate baud_for(UartMode m) const noexcept;

    UartMode mode() const noexcept { return rt_.mode; }

    MidiLinkMode midilink() const noexcept { return rt_.midilink; }

    bool uart_capable() const noexcept { return rt_.uart_capable; }

    struct Stats {
        infra::Tally mode_writes{};
        infra::Tally loads{};
        infra::Tally handoff_drops{};
    };

    Stats stats() const noexcept {
        Stats s = rt_.stats;
        s.handoff_drops = infra::Tally{rt_.handoff_drops.get()};
        return s;
    }

private:
    friend struct UartModeControllerTestAccess;

    struct BaudSpaceState {

        struct Slot {
            std::size_t v = 0;

            [[nodiscard]] static constexpr Slot of(std::size_t i) noexcept { return Slot{i}; }

            [[nodiscard]] constexpr cores::BaudRate chosen(
                std::span<const cores::BaudRate> speeds
            ) const noexcept {
                return v < speeds.size() ? speeds[v] : cores::BaudRate{};
            }

            friend constexpr bool operator==(Slot, Slot) = default;
        };

        [[nodiscard]] bool empty() const noexcept { return table.empty(); }

        BaudTable table{};
        Slot latched{};
    };

    struct Rt {
        UartMode mode = UartMode::None;
        MidiLinkMode midilink = MidiLinkMode::FSynth;
        bool uart_capable = false;

        bool usb_ser = false;

        BaudSpaceState uart{};
        BaudSpaceState midi{};
        BaudSpaceState mlink{BaudTable{kMlinkSpeeds}};
        FixedStr<kUartNameMax, StrFit::Clip> core_name{};
        FixedStr<kUartNameMax, StrFit::Clip> rbf_name{};
        Stats stats{};
        xthread::Counter handoff_drops{};
    };

    [[nodiscard]] BaudSpaceState& space_of_(BaudSpace s) noexcept;
    [[nodiscard]] const BaudSpaceState& space_of_(BaudSpace s) const noexcept;

    [[nodiscard]] std::span<const cores::BaudRate> offered_(const BaudSpaceState& s) const noexcept;

    [[nodiscard]] cores::BaudRate latched_(const BaudSpaceState& s) const noexcept;

    void latch_(BaudSpaceState& s, cores::BaudRate baud) const noexcept;

    void adopt_(const UartBinding& binding) noexcept;

    [[nodiscard]] Ex<void> apply_(proto::ILinkFrame& frame, UartPersist pair, bool teardown);

    void post_(const UartHandoff& h) noexcept;

    const infra::OptRef<Handoffs> inbox_;
    Rt rt_{};
};

}
