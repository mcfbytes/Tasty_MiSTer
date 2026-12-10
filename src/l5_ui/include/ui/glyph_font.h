// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/prelude.h"
#include "ui/glyph_rom.h"

namespace mister::ui {

inline constexpr std::size_t kFontFileMaxBytes = std::size_t{kGlyphCount} * kGlyphBytes;

class GlyphFont {
public:
    using Glyph = std::array<std::uint8_t, kGlyphBytes>;

    [[nodiscard]] static GlyphFont rom() noexcept;

    [[nodiscard]] static Ex<GlyphFont> load(std::span<const std::byte> file) noexcept;

    [[nodiscard]] const Glyph& glyph(std::uint8_t code) const noexcept { return glyphs_[code]; }

private:
    std::array<Glyph, kGlyphCount> glyphs_{};
};

}
