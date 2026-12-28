// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/tape_window.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/osd_renderer.h"

namespace mister::ui {

std::string tape_window_text(const cores::TapeProgress& tape) {
    constexpr std::array<char, 6> kSteps{'\x8C', '\x8E', '\x8F', '\x90', '\x91', '\x7F'};
    constexpr std::uint64_t kCells = 28;
    constexpr std::uint64_t kLast = kSteps.size() * kCells - 1;
    std::string text = "CAS Tape\n\n ";
    text.append(tape.name.view()).append("\n ");
    const std::uint64_t whole = tape.size.file_word<std::uint64_t>();
    if (whole == 0)
        return text;
    const std::uint64_t at = tape.at.seek_word();
    const std::uint64_t step = std::min(at * kLast / whole, kLast);
    text.append(static_cast<std::size_t>(step / kSteps.size()), glyph_char(Glyph::BarFilled));
    text.push_back(kSteps[static_cast<std::size_t>(step % kSteps.size())]);
    return text;
}

}
