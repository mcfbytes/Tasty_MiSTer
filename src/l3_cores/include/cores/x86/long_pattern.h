// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "cores/x86/dos_entry.h"

namespace mister::cores::x86 {

class LongPattern {
public:
    enum class Over : std::uint8_t { BothNames, DosNames };

    LongPattern(std::string_view leaf, Over over);

    [[nodiscard]] bool matches(const DosEntry& entry) const;

    [[nodiscard]] bool has_wildcard() const noexcept;

private:
    [[nodiscard]] bool takes_(std::string_view name) const;

    std::string leaf_;
    std::u16string units_;
    Over over_;
};

}
