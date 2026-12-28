// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/dos_pattern.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>

namespace mister::cores::x86 {

namespace {

constexpr char kStar = '*';

[[nodiscard]] std::string field_of(std::string_view text, std::size_t width) {
    const std::size_t star = std::min(text.find(kStar), text.size());
    std::string out{text.substr(0, std::min(star, width))};
    if (star < text.size())
        out.resize(width, DosPattern::kAny);
    return out;
}

}

DosPattern DosPattern::of(std::string_view leaf) noexcept {
    if (leaf == "." || leaf == "..")
        return DosPattern{Name83::spelled({.base = leaf})};
    const std::size_t dot = std::min(leaf.find('.'), leaf.size());
    const std::string base = field_of(leaf.substr(0, dot), Name83::kNameBytes);
    const std::string ext = field_of(
        leaf.substr(std::min(dot + 1, leaf.size())),
        Name83::kExtBytes
    );
    return DosPattern{Name83::spelled({.base = base, .ext = ext})};
}

bool DosPattern::matches(const Name83& name) const noexcept {
    for (const auto& [place, letter] : std::views::zip(places.text, name.text))
        if (place != kAny && place != letter)
            return false;
    return true;
}

}
