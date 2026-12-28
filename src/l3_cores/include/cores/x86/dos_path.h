// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mister::cores::x86 {

struct DosPath {
    DosPath() = default;

    [[nodiscard]] static DosPath of(std::string_view guest_name);

    [[nodiscard]] std::span<const std::string> parts() const noexcept { return parts_; }

    [[nodiscard]] bool leaves_share() const noexcept { return leaves_share_; }

    [[nodiscard]] std::string_view leaf() const noexcept {
        return parts_.empty() ? std::string_view{} : std::string_view{parts_.back()};
    }

    friend bool operator==(const DosPath&, const DosPath&) = default;

private:
    std::vector<std::string> parts_{};
    bool leaves_share_ = false;
};

}
