// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace mister::cores {

class ConfigStem {
public:
    explicit constexpr ConfigStem(std::string_view core) noexcept : text_(core) {}

    [[nodiscard]] constexpr std::string_view view() const noexcept { return text_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return text_.empty(); }

private:
    std::string_view text_;
};

}
