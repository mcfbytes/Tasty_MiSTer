// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/disc_name.h"

#include <array>
#include <cstddef>
#include <optional>

#include "infra/ascii.h"
#include "infra/path_parts.h"

namespace mister::svc::disc {
namespace {

constexpr std::string_view kSeparators = " _-";
constexpr std::string_view kBeforeMark = " _-([{";
constexpr std::string_view kBehindMark = " _-)]}";
constexpr std::array<std::string_view, 3> kMarkWords{"disc", "disk", "cd"};
constexpr std::string_view kOf = "of";

constexpr bool is_disc_number(char c) noexcept {
    return c >= '1' && c <= '9';
}

constexpr bool is_disc_letter(char c) noexcept {
    const char low = infra::ascii_lower(c);
    return low >= 'a' && low <= 'd';
}

constexpr bool word_over(std::string_view rest) noexcept {
    return rest.empty() || !infra::ascii_alnum(rest.front());
}

constexpr std::optional<std::string_view> behind_disc_no(std::string_view rest) noexcept {
    rest = infra::trim_start_matches(rest, kSeparators);
    if (rest.empty() || !(is_disc_number(rest.front()) || is_disc_letter(rest.front())))
        return std::nullopt;
    rest.remove_prefix(1);
    const std::string_view next = infra::trim_start_matches(rest, kSeparators);
    if (infra::istarts_with(next, kOf)) {
        const std::string_view count = infra::trim_start_matches(
            next.substr(kOf.size()),
            kSeparators
        );
        if (!count.empty() && is_disc_number(count.front()) && word_over(count.substr(1)))
            return count.substr(1);
    }
    if (word_over(rest))
        return rest;
    return std::nullopt;
}

struct AroundMark {
    std::string_view before;
    std::string_view behind;

    [[nodiscard]] constexpr bool bare() const noexcept { return before.empty(); }

    [[nodiscard]] constexpr bool only() const noexcept { return bare() && behind.empty(); }
};

constexpr std::optional<AroundMark> mark_at(std::string_view name, std::size_t at) noexcept {
    if (at != 0 && infra::ascii_alnum(name[at - 1]))
        return std::nullopt;
    const std::string_view rest = name.substr(at);
    for (const std::string_view word : kMarkWords) {
        if (!infra::istarts_with(rest, word))
            continue;
        if (const auto behind = behind_disc_no(rest.substr(word.size())))
            return AroundMark{
                .before = infra::trim_end_matches(name.substr(0, at), kBeforeMark),
                .behind = infra::trim_start_matches(*behind, kBehindMark)
            };
    }
    return std::nullopt;
}

constexpr std::optional<AroundMark> last_mark(std::string_view name) noexcept {
    for (std::size_t at = name.size(); at-- != 0;) {
        if (const auto mark = mark_at(name, at))
            return mark;
    }
    return std::nullopt;
}

}

bool one_game_by_name(std::string_view a, std::string_view b) noexcept {
    const std::string_view name_a = infra::stem(a);
    const std::string_view name_b = infra::stem(b);
    const std::optional<AroundMark> mark_a = last_mark(name_a);
    if (infra::ieq(name_a, name_b) && !(mark_a && mark_a->only()))
        return true;
    const std::optional<AroundMark> mark_b = last_mark(name_b);
    if (!mark_a || !mark_b || !infra::ieq(mark_a->before, mark_b->before))
        return false;
    if (!mark_a->bare())
        return true;

    return infra::dir_or_empty(a) == infra::dir_or_empty(b)
        && infra::ieq(mark_a->behind, mark_b->behind);
}

}
