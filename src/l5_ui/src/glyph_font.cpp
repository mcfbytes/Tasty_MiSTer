// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/glyph_font.h"

#include <algorithm>

#include "infra/error.h"

namespace mister::ui {

GlyphFont GlyphFont::rom() noexcept {
    GlyphFont f{};
    for (std::size_t g = 0; g < kGlyphCount; ++g)
        for (std::size_t b = 0; b < kGlyphBytes; ++b)
            f.glyphs_[g][b] = kGlyphRom[g][b];
    return f;
}

namespace {

struct GlyphRun {
    std::size_t v = 0;

    [[nodiscard]] constexpr std::size_t bytes() const noexcept { return v * kGlyphBytes; }

    [[nodiscard]] std::span<GlyphFont::Glyph> after(
        std::span<GlyphFont::Glyph> table
    ) const noexcept {
        return table.subspan(v);
    }
};

constexpr GlyphRun kRomPrefix{32};

constexpr GlyphRun kPlain{96};

struct FileGlyph {
    std::span<const std::byte> v;

    [[nodiscard]] GlyphFont::Glyph columns() const noexcept {
        constexpr unsigned kLeftmostBit = 0x80U;
        GlyphFont::Glyph out{};
        for (std::size_t column = 0; column < out.size(); ++column) {
            const unsigned mask = kLeftmostBit >> column;
            unsigned strip = 0;
            for (std::size_t row = 0; row < v.size() && row < kGlyphBytes; ++row)
                if ((std::to_integer<unsigned>(v[row]) & mask) != 0)
                    strip |= 1U << row;
            out[column] = static_cast<std::uint8_t>(strip);
        }
        return out;
    }
};

struct FontLayout {
    GlyphRun kept;
    std::span<const std::byte> rows;
};

FontLayout layout_of(std::span<const std::byte> file) noexcept {
    if (file.size() == kPlain.bytes())
        return FontLayout{kRomPrefix, file};
    const std::span<const std::byte> prefix = file.first(std::min(file.size(), kRomPrefix.bytes()));
    for (const std::byte b : prefix)
        if (b != std::byte{0})
            return FontLayout{GlyphRun{}, file};
    return FontLayout{kRomPrefix, file.subspan(prefix.size())};
}

}

Ex<GlyphFont> GlyphFont::load(std::span<const std::byte> file) noexcept {
    if (file.empty())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});

    const FontLayout at = layout_of(file.first(std::min(file.size(), kFontFileMaxBytes)));
    GlyphFont f = rom();
    const std::span<Glyph> table = at.kept.after(f.glyphs_);
    for (std::size_t g = 0, pos = 0; g < table.size() && pos < at.rows.size();
         ++g, pos += kGlyphBytes)
        table[g] = FileGlyph{at.rows.subspan(pos)}.columns();
    return f;
}

}
