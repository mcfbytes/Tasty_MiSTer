// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/uart_performer.h"

#include <optional>
#include <string_view>

#include "app/midi_link_facts.h"
#include "app/process_integration.h"
#include "os/file_create.h"

namespace mister::app {
namespace {

constexpr const char* kUartSpeedFile = "/tmp/UART_SPEED";
constexpr const char* kCoreNameFile = "/tmp/CORENAME";
constexpr const char* kRbfNameFile = "/tmp/RBFNAME";

}

void UartPerformer::on(const UartHandoff::MidiLink& a) {
    TASTY_SEAT_BODY(UartPerformer);
    for (const char* p : kMidiLinkRemovalOrder)
        (void)os::remove_file(p);
    const std::optional<std::string_view> sentinel = midi_link_facts(a.mode).sentinel;
    if (sentinel.has_value())
        (void)proc::write_tmp_handoff(sentinel->data(), std::string_view{});
}

void UartPerformer::on(const UartHandoff::Mode& a) {
    TASTY_SEAT_BODY(UartPerformer);
    (void)proc::write_tmp_handoff(kCoreNameFile, a.core.view());
    (void)proc::write_tmp_handoff(kRbfNameFile, a.rbf.view());
    (void)proc::write_tmp_handoff(kUartSpeedFile, a.baud.text().view());
    script_spawns_.add(1);
    if (const auto r = proc::uartmode_script(static_cast<std::uint8_t>(a.mode)); !r) {
        script_failures_.add(1);
    } else if (!r->succeeded()) {

        script_nonzero_.add(1);
    }
}

void UartPerformer::misrouted(const UartHandoff&) noexcept {
    TASTY_SEAT_BODY(UartPerformer);
    handoff_misrouted_.add(1);
}

}
