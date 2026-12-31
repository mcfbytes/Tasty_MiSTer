// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "app/crt_console.h"
#include "app/terminal_recipe.h"
#include "infra/ascii.h"
#include "os/path_buf.h"

namespace mister::app {

class TerminalScript {
public:
    [[nodiscard]] static TerminalScript for_user_script(
        std::string_view path,
        std::optional<CrtConsole> crt = std::nullopt
    );

    [[nodiscard]] static TerminalScript for_document(
        std::string_view path,
        std::optional<CrtConsole> crt = std::nullopt
    );

    [[nodiscard]] std::string_view text() const noexcept { return text_; }

    [[nodiscard]] std::string_view path() const noexcept { return path_; }

private:
    TerminalScript(std::string_view path, std::string text) noexcept
        : path_(path),
          text_(std::move(text)) {}

    std::string path_;
    std::string text_;
};

namespace detail {

inline std::string single_quoted(std::string_view s) {
    std::string out;
    out.push_back('\'');
    for (const char c : s) {
        if (c == '\'')
            out.append("'\\''");
        else
            out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

inline std::string font_line(std::optional<CrtConsole> crt) {
    std::array<char, os::kVtTtyPathBuf> node{};
    const auto tty = kTerminalVt.tty_path(std::span<char>(node));
    if (!crt || !tty)
        return {};
    std::string line{"setfont -C "};
    line.append(*tty).append(" /usr/share/consolefonts/").append(crt->font());
    line.append(".psfu.gz\n");
    return line;
}

}

inline TerminalScript TerminalScript::for_document(
    std::string_view path,
    std::optional<CrtConsole> crt
) {
    const std::string file = detail::single_quoted(path);
    std::string text;
    text.append("#!/bin/bash\n");
    text.append("export LC_ALL=en_US.UTF-8\n");
    text.append("export HOME=/root\n");
    text.append("export LESSKEY=/media/fat/linux/lesskey\n");
    text.append(detail::font_line(crt));
    text.append("cd \"$(dirname ").append(file).append(")\"\n");
    if (infra::iends_with(path, ".pdf")) {
        text.append("/media/fat/linux/pdfviewer --zoom_to_fit --cache_size=1 ").append(file);
    } else if (infra::iends_with(path, ".md")) {
        text.append("/media/fat/linux/glow --style dark ").append(file).append(" | less -R");
    } else {
        text.append("less ").append(file);
    }
    text.append("\nEXITSTATUS=$?\n");
    text.append("echo \"Press any key to continue\"\n");
    text.append("exit $EXITSTATUS\n");
    return TerminalScript{path, std::move(text)};
}

inline TerminalScript TerminalScript::for_user_script(
    std::string_view path,
    std::optional<CrtConsole> crt
) {
    std::string text;
    text.append("#!/bin/bash\n");
    text.append("export LC_ALL=en_US.UTF-8\n");
    text.append("export HOME=/root\n");
    text.append(detail::font_line(crt));
    text.append("cd \"$(dirname ");
    text.append(detail::single_quoted(path));
    text.append(")\"\n");
    text.append(detail::single_quoted(path));
    text.append("\necho \"Press any key to continue\"\n");
    return TerminalScript{path, std::move(text)};
}

}
