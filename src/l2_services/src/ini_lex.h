// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "svc/config/ini_charset.h"

namespace mister::svc::ini_lex {

inline constexpr std::size_t kIniLineSize = 1024;
inline constexpr char kCommentChar = ';';
inline constexpr char kLineEnd = '\n';

enum class LineStop : std::uint8_t { Newline, Nul, TextEnd };

struct KeptLine {
    std::size_t kept = 0;
    std::size_t next = 0;
    LineStop stop = LineStop::TextEnd;
};

template <class Take>
    requires std::invocable<Take&, char, std::size_t>
[[nodiscard]] KeptLine keep_line(std::string_view text, std::size_t from, Take&& take) {
    KeptLine out;
    std::size_t taken = 0;
    bool ignore = false;
    bool skip = true;
    for (std::size_t i = from;; ++i) {
        if (i == text.size()) {
            out.next = i;
            out.stop = LineStop::TextEnd;
            return out;
        }
        const char c = text[i];
        if (c == '\0') {
            out.next = i + 1;
            out.stop = LineStop::Nul;
            return out;
        }
        if (!infra::ascii_blank(c))
            skip = false;
        if (taken >= kIniLineSize - 1 || c == kCommentChar)
            ignore = true;
        if (c == kLineEnd) {
            out.next = i + 1;
            out.stop = LineStop::Newline;
            return out;
        }
        if (config_parser::admits(c) && !ignore && !skip) {
            take(c, i);
            ++taken;
            if (!infra::ascii_blank(c))
                out.kept = taken;
        }
    }
}

[[nodiscard]] inline bool is_video_header(std::string_view name) noexcept {
    constexpr char kAssign = '=';
    constexpr std::string_view kVideoSection = "video";
    const std::size_t eq = name.rfind(kAssign);
    return eq != std::string_view::npos
        && infra::icompare_n(name, kVideoSection, infra::ByteCount{eq}) == 0;
}

}
