// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace mister::hal {

enum class DtIdentity : std::uint8_t { CompatibleOnly, CompatibleAndModel };

class DtModelText {
public:
    using Buffer = std::array<char, 129>;

    [[nodiscard]] static constexpr std::optional<DtModelText> of(
        std::span<const char> raw
    ) noexcept {
        DtModelText t;
        if (raw.empty() || raw.size() >= t.text_.size() || raw.back() != '\0')
            return std::nullopt;
        auto out = t.text_.begin();
        for (const char c : raw.first(raw.size() - 1)) {
            if (c == '\0')
                return std::nullopt;
            *out++ = c;
        }
        return t;
    }

    [[nodiscard]] constexpr std::string_view view() const noexcept { return {text_.data()}; }

private:
    constexpr DtModelText() noexcept = default;
    Buffer text_{};
};

}
