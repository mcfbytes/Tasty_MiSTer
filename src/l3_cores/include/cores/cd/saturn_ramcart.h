// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/prelude.h"
#include "proto/ram_cart.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores::cd {

struct SaturnProduct {
    std::string_view number{};

    [[nodiscard]] bool is(std::string_view word) const noexcept;
};

[[nodiscard]] std::optional<proto::RamCart> ram_cart_on_line(
    std::string_view line,
    SaturnProduct game
) noexcept;

[[nodiscard]] proto::RamCart ram_cart_of(
    const svc::Vfs& vfs,
    std::string_view home,
    SaturnProduct game
);

}
