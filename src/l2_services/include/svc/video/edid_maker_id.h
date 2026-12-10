// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/endian.h"

namespace mister::svc::video {

struct EdidMakerId {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr EdidMakerId from_bytes(
        std::span<const std::byte, 2> be
    ) noexcept {
        return EdidMakerId{infra::load_be<std::uint16_t>(be)};
    }

    [[nodiscard]] static std::optional<EdidMakerId> from_hex(std::string_view text) noexcept;

    friend constexpr bool operator==(EdidMakerId, EdidMakerId) = default;
};

[[nodiscard]] std::optional<EdidMakerId> edid_maker_id(std::span<const std::byte> edid) noexcept;

}
