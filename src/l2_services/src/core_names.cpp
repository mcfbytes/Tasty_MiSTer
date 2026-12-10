// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/core_names.h"

#include <bit>

namespace mister::svc {

namespace {

constexpr std::size_t kDisplayMaxChars = 255;
constexpr char kSpace = ' ';
constexpr char8_t kFirstPrintable = u8' ';
constexpr char kColon = ':';
constexpr char kComment = '#';

[[nodiscard]] constexpr bool is_control(char c) noexcept {
    return std::bit_cast<char8_t>(c) < kFirstPrintable;
}

[[nodiscard]] constexpr bool is_blank(char c) noexcept {
    return c == kSpace || c == '\t';
}

}  // namespace

CoreNames CoreNames::parse(std::string_view text) {
    CoreNames out;
    while (!text.empty()) {
        const std::size_t eol = text.find_first_of("\r\n");
        std::string_view line = text.substr(0, eol);
        text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);

        while (!line.empty() && is_blank(line.front()))
            line.remove_prefix(1);
        if (line.empty() || line.front() == kComment)
            continue;
        const std::size_t colon = line.find(kColon);
        if (colon == std::string_view::npos || colon == 0)
            continue;

        std::string_view stem = line.substr(0, colon);
        std::string_view rest = line.substr(colon + 1);
        while (!rest.empty() && is_blank(rest.front()))
            rest.remove_prefix(1);
        std::size_t len = 0;
        while (len < rest.size() && len < kDisplayMaxChars && !is_control(rest[len]))
            ++len;
        if (len == 0)
            continue;

        bool seen = false;
        for (const Row& r : out.rows_)
            if (r.stem == stem) {
                seen = true;
                break;
            }
        if (seen)
            continue;
        out.rows_.push_back(Row{std::string{stem}, std::string{rest.substr(0, len)}});
    }
    return out;
}

std::optional<std::string_view> CoreNames::display_name(std::string_view stem) const noexcept {
    for (const Row& r : rows_)
        if (r.stem == stem)
            return std::string_view{r.display};
    return std::nullopt;
}

}  // namespace mister::svc
