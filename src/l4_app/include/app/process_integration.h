// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

#include "app/mt32_sysex.h"
#include "app/uart_modes.h"
#include "cores/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/child_process.h"

namespace mister::app::proc {

[[nodiscard]] Ex<os::ChildProcessExit> uartmode_script(UartMode mode);
[[nodiscard]] Ex<void> mlinkutil_baud(cores::BaudRate baud);
[[nodiscard]] Ex<void> mlinkutil_soundfont(std::string_view relative_path);

[[nodiscard]] Ex<void> mlinkutil_sysex(const Mt32SysEx& message);

[[nodiscard]] bool mlinkutil_listening() noexcept;

[[nodiscard]] std::string midilink_soundfont();

[[nodiscard]] bool usb_midi_present() noexcept;

static_assert(
    std::is_same_v<decltype(midilink_soundfont()), std::string>,
    "item: midilink_soundfont() must return an OWNING std::string"
);

[[nodiscard]] Ex<void> killall(const char* name);

void widen_ui_affinity() noexcept;
void restore_ui_affinity() noexcept;

[[nodiscard]] Ex<void> write_tmp_handoff(const char* path, std::string_view contents);

}
