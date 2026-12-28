// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace mister::cores::x86 {

struct SharePath {
    static constexpr std::string_view kRoot = ".";

    SharePath() = default;

    [[nodiscard]] std::string_view view() const noexcept { return text_; }

    [[nodiscard]] bool is_root() const noexcept { return text_ == kRoot; }

    [[nodiscard]] SharePath child(std::string_view host_name) const {
        SharePath out;
        if (is_root()) {
            out.text_.assign(host_name);
            return out;
        }
        out.text_ = text_;
        out.text_.push_back('/');
        out.text_.append(host_name);
        return out;
    }

    friend bool operator==(const SharePath&, const SharePath&) = default;

private:
    std::string text_{kRoot};
};

enum class LastName : std::uint8_t { Host, Pattern };

}
