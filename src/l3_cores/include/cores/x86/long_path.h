// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mister::cores::x86 {

struct LongPath {
    LongPath() = default;

    [[nodiscard]] static LongPath of(std::string_view asked);

    [[nodiscard]] std::span<const std::string> parts() const noexcept { return parts_; }

    [[nodiscard]] bool leaves_share() const noexcept { return leaves_share_; }

    [[nodiscard]] std::string_view leaf() const noexcept {
        return parts_.empty() ? std::string_view{} : std::string_view{parts_.back()};
    }

    friend bool operator==(const LongPath&, const LongPath&) = default;

private:
    std::vector<std::string> parts_{};
    bool leaves_share_ = false;
};

}
