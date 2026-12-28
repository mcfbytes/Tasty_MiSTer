// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/long_pattern.h"

#include <algorithm>
#include <cstddef>
#include <optional>

#include "cores/x86/dos_pattern.h"
#include "infra/utf16.h"

namespace mister::cores::x86 {

namespace {

constexpr char16_t kStar = u'*';
constexpr char16_t kOne = u'?';
constexpr char16_t kDot = u'.';

struct Rest {
    std::u16string_view pattern{};
    std::u16string_view text{};

    [[nodiscard]] constexpr bool empty() const noexcept { return pattern.empty() && text.empty(); }

    [[nodiscard]] constexpr bool agrees() const noexcept {
        return !pattern.empty()
            && !text.empty()
            && infra::utf16_upper(pattern.front()) == infra::utf16_upper(text.front());
    }
};

[[nodiscard]] bool match(Rest rest) noexcept {
    std::optional<Rest> star;
    for (;;) {
        if (rest.pattern.starts_with(kStar)) {
            rest.pattern.remove_prefix(1);
            star = rest;
            continue;
        }
        if (rest.pattern.starts_with(kOne)) {
            rest.pattern.remove_prefix(1);
            if (!rest.text.empty() && rest.text.front() != kDot)
                rest.text.remove_prefix(1);
            continue;
        }
        if (rest.empty())
            return true;
        if (rest.agrees()) {
            rest.pattern.remove_prefix(1);
            rest.text.remove_prefix(1);
            continue;
        }
        if (!star || star->text.empty())
            return false;
        star->text.remove_prefix(1);
        rest = *star;
    }
}

}

LongPattern::LongPattern(std::string_view leaf, Over over)
    : leaf_(leaf),
      units_(infra::utf16_of(leaf)),
      over_(over) {}

bool LongPattern::matches(const DosEntry& entry) const {
    if (over_ == Over::DosNames)
        return DosPattern::of(leaf_).matches(entry.dos);
    return takes_(entry.host) || takes_(entry.dos.dotted());
}

bool LongPattern::has_wildcard() const noexcept {
    return units_.contains(kStar) || units_.contains(kOne);
}

bool LongPattern::takes_(std::string_view name) const {
    std::u16string text = infra::utf16_of(name);

    if (units_.contains(kDot) && !text.contains(kDot))
        text.push_back(kDot);
    return match({.pattern = units_, .text = text});
}

}
