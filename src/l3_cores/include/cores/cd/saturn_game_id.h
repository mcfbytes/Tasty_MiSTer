// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "svc/disc/disc_identity.h"

namespace mister::cores::cd {

inline constexpr std::size_t kSaturnBootHeaderBytes = 256;
inline constexpr std::string_view kSaturnBootMark = "SEGA SEGASATURN ";

[[nodiscard]] inline svc::disc::DiscIdText saturn_game_id(
    std::span<const std::uint8_t, kSaturnBootHeaderBytes> header
) noexcept {
    constexpr std::size_t kIdAt = 0x20;
    constexpr std::size_t kIdChars = 10;
    constexpr auto kPad = [](char c) {
        return c == ' ' || c == '\0';
    };
    constexpr auto kBreak = [](char c) {
        return infra::ascii_space(c) || c == '\0';
    };
    svc::disc::DiscIdText id{};
    if (!infra::as_text(header).starts_with(kSaturnBootMark))
        return id;
    const std::string_view text = infra::trim_end_matches(
        infra::as_text(header.subspan<kIdAt, kIdChars>()),
        kPad
    );
    for (const char c : text) {
        if (kBreak(c))
            return {};
        const char upper = infra::ascii_upper(c);
        id.append(std::string_view(&upper, 1));
    }
    return id;
}

}
