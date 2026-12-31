// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <optional>
#include <string>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

struct RbfStem final {
    std::string_view text{};

    struct BuildRank {
        bool own = false;
        std::string_view name{};
        auto operator<=>(const BuildRank&) const = default;
    };

    [[nodiscard]] static RbfStem of(std::string_view file_name) noexcept;

    [[nodiscard]] std::optional<BuildRank> rank(std::string_view file_name) const noexcept;
};

[[nodiscard]] Ex<std::string> resolve_rbf_name(
    const svc::Vfs& vfs,
    std::string_view dir,
    std::string_view want,
    bool arcade
);

}
