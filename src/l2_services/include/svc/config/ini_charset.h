// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::svc::config_parser {

[[nodiscard]] constexpr bool admits(char c) noexcept {

    return (c >= 'a' && c <= 'z')
        || (c >= 'A' && c <= 'Z')
        || (c >= '0' && c <= '9')
        || c == '['
        || c == ']'
        || c == '('
        || c == ')'
        || c == '-'
        || c == '+'
        || c == '/'
        || c == '='
        || c == '#'
        || c == '$'
        || c == '@'
        || c == '_'
        || c == ','
        || c == '.'
        || c == '!'
        || c == '*'
        || c == ':'
        || c == '~'
        || c == ' '
        || c == '\t';
}

}
