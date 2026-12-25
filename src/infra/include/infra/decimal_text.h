// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <span>
#include <string_view>

namespace mister::infra {

class DecimalText {
public:
    template <std::integral I>
    constexpr explicit DecimalText(I n) noexcept {
        (void)std::to_chars(buf_.data(), buf_.data() + buf_.size() - 1, n);
    }

    template <std::integral I>
    [[nodiscard]] static constexpr DecimalText zero_padded(I n, std::size_t width) noexcept {
        DecimalText out{n};
        const std::span<char> field = std::span{out.buf_}.first(out.buf_.size() - 1);
        const std::size_t have = out.view().size();
        const std::size_t want = std::min(width, field.size());
        if (have >= want)
            return out;

        const std::span<char> zeros = field.first(want).subspan(have);
        std::ranges::fill(zeros, '0');
        const std::span<char> digits = field.first(want).subspan(n < 0 ? std::size_t{1} : 0);
        std::ranges::rotate(digits, digits.end() - std::ssize(zeros));
        return out;
    }

    [[nodiscard]] constexpr std::string_view view() const noexcept {
        return std::string_view{buf_.data()};
    }

    [[nodiscard]] const char* c_str() const noexcept { return buf_.data(); }

private:
    std::array<char, std::numeric_limits<std::uint64_t>::digits10 + 2> buf_{};
};

}
