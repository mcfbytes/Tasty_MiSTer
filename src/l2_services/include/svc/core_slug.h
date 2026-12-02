// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "hal/core_name.h"

namespace mister::svc {

class CoreSlug {
public:
    constexpr CoreSlug() noexcept = default;

    [[nodiscard]] static constexpr std::optional<CoreSlug> of(std::string_view s) noexcept {
        if (s.empty())
            return CoreSlug{};
        if (!hal::CoreName::of(s))
            return std::nullopt;
        return CoreSlug{s};
    }

    [[nodiscard]] constexpr std::string_view view() const noexcept { return text_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return text_.empty(); }

    friend constexpr bool operator==(const CoreSlug&, const CoreSlug&) = default;

private:
    constexpr explicit CoreSlug(std::string_view s) noexcept : text_(s) {}

    std::string_view text_{};
};

}
