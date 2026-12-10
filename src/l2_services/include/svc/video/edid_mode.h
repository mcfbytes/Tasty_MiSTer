// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "svc/video/modeline.h"

namespace mister::svc::video {

enum class EdidSink : std::uint8_t { Hdmi, Dvi };

[[nodiscard]] std::optional<Modeline> edid_preferred_mode(std::span<const std::byte> edid) noexcept;

[[nodiscard]] std::optional<EdidSink> edid_sink(std::span<const std::byte> edid) noexcept;

[[nodiscard]] bool edid_full_hd(std::span<const std::byte> edid) noexcept;

}
