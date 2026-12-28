// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "infra/ascii.h"

namespace mister::cores::x86 {

struct Name83 {
    static constexpr std::size_t kBytes = 11;
    static constexpr std::size_t kNameBytes = 8;
    static constexpr std::size_t kExtBytes = 3;
    static constexpr char kPad = ' ';

    static constexpr char kAliasMark = '~';

    struct Parts {
        std::string_view base{};
        std::string_view ext{};
    };

    std::array<char, kBytes> text{};

    [[nodiscard]] static constexpr bool takes(char c) noexcept {
        constexpr std::string_view kMarks = "$%'-_@~`!(){}^#&";
        return infra::ascii_alnum(c) || kMarks.contains(c);
    }

    [[nodiscard]] static Name83 spelled(Parts parts) noexcept;

    [[nodiscard]] static std::optional<Name83> exact(std::string_view host_name) noexcept;

    [[nodiscard]] static std::optional<Name83> asked(std::string_view guest_name) noexcept;

    [[nodiscard]] static Name83 echoed(std::string_view guest_name) noexcept;

    [[nodiscard]] static constexpr Name83 volume_label() noexcept {
        Name83 out{};
        out.text = {'M', 'i', 'S', 'T', 'e', 'r', kPad, kPad, kPad, kPad, kPad};
        return out;
    }

    void store(std::span<std::byte, kBytes> out) const noexcept;

    [[nodiscard]] constexpr std::string_view view() const noexcept {
        return {text.data(), text.size()};
    }

    [[nodiscard]] std::string dotted() const;

    friend constexpr bool operator==(Name83, Name83) = default;
    friend constexpr auto operator<=>(Name83, Name83) = default;
};

static_assert(Name83::kNameBytes + Name83::kExtBytes == Name83::kBytes);

}
