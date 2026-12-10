// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "svc/bootcore_candidate.h"
#include "svc/bootcore_delay.h"

namespace mister::svc {

inline constexpr std::string_view kLastcoreFile = "lastcore.dat";

enum class BootcoreKind : std::uint8_t { LastCore, LastExactCore, CoreName, ExactCoreName };

[[nodiscard]] std::string_view bootcore_kind_word(BootcoreKind kind) noexcept;

struct BootcoreTarget {
    BootcoreKind kind = BootcoreKind::CoreName;
    std::string name{};

    [[nodiscard]] static std::optional<BootcoreTarget> of(std::string_view ini);

    [[nodiscard]] constexpr bool keeps_lastcore() const noexcept {
        return kind == BootcoreKind::LastCore || kind == BootcoreKind::LastExactCore;
    }

    [[nodiscard]] std::optional<BootcoreCandidate> candidate(std::string_view file) const noexcept;
};

[[nodiscard]] std::optional<std::string> lastcore_name(BootcoreKind kind, std::string_view path);

[[nodiscard]] std::string_view bootcore_shown_name(std::string_view path) noexcept;

}
