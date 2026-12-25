// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

namespace mister::ui {

class DocumentRequest {
public:
    explicit DocumentRequest(std::string path) noexcept : path_(static_cast<std::string&&>(path)) {}

    [[nodiscard]] std::string_view path() const noexcept { return path_; }

private:
    std::string path_;
};

}
