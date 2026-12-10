// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mister::svc {

class CoreNames {
public:
    [[nodiscard]] static CoreNames parse(std::string_view text);

    [[nodiscard]] std::optional<std::string_view> display_name(
        std::string_view stem
    ) const noexcept;

    [[nodiscard]] std::size_t size() const noexcept { return rows_.size(); }

private:
    struct Row {
        std::string stem;
        std::string display;
    };

    std::vector<Row> rows_{};
};

}
