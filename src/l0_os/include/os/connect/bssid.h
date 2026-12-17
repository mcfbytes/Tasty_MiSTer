// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

#include "infra/error.h"
#include "infra/hex_text.h"
#include "infra/prelude.h"
#include "os/connect/hex_digit.h"

namespace mister::os::connect {

class Bssid {
public:
    static constexpr std::size_t kOctets = 6;
    static constexpr std::size_t kTextChars = kSixOctetChars;
    static constexpr char kSep = ':';

    [[nodiscard]] static Ex<Bssid> parse(std::string_view text) noexcept {
        const std::optional<SixOctets> octets = parse_six_octets(text, kSep);
        if (!octets)
            return std::unexpected(infra::refused(Errc::bad_format));
        Bssid out;
        out.octets_ = *octets;
        return out;
    }

    class Text {
    public:
        [[nodiscard]] std::string_view view() const noexcept { return {text_.data(), length_}; }

        [[nodiscard]] const char* c_str() const noexcept { return text_.data(); }

    private:
        friend class Bssid;
        std::array<char, kTextChars + 1> text_{};
        std::size_t length_ = 0;
    };

    [[nodiscard]] Text format() const noexcept {
        Text out;
        format_six_octets(octets_, kSep, infra::HexCase::Upper, out.text_);
        out.length_ = kTextChars;
        return out;
    }

    friend constexpr bool operator==(const Bssid&, const Bssid&) = default;

private:
    SixOctets octets_{};
};

static_assert(std::is_trivially_copyable_v<Bssid>);
static_assert(std::has_unique_object_representations_v<Bssid>);
static_assert(sizeof(Bssid) == Bssid::kOctets);

}
