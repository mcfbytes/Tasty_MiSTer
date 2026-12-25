// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace mister::svc {

class CoreSlug {
public:
    constexpr CoreSlug() noexcept = default;

    [[nodiscard]] static constexpr CoreSlug of(std::string_view s) noexcept { return CoreSlug{s}; }

    [[nodiscard]] constexpr std::string_view view() const noexcept { return text_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return text_.empty(); }

    friend constexpr bool operator==(const CoreSlug&, const CoreSlug&) = default;

private:
    constexpr explicit CoreSlug(std::string_view s) noexcept : text_(s) {}

    std::string_view text_{};
};

}
