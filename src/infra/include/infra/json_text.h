// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <expected>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/json_lex.h"
#include "infra/seat.h"
#include "infra/utf8_seq.h"

namespace mister::infra {

namespace detail {
template <std::size_t kDepth>
[[nodiscard]] std::expected<void, JsonRefusal> json_check(std::string_view rest) noexcept;
}
class JsonValue;
class JsonMembers;

class JsonText {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr JsonText() noexcept = default;

    [[nodiscard]] bool equals(std::string_view utf8) const noexcept {
        std::string_view rest = body_;
        while (!rest.empty()) {
            const std::expected<Utf8Char, JsonRefusal> c = detail::json_take_char(rest);
            if (!c || !utf8.starts_with(c->view()))
                return false;
            utf8.remove_prefix(c->view().size());
        }
        return utf8.empty();
    }

    template <std::size_t N>
    [[nodiscard]] bool decode(FixedStr<N, StrFit::Reject>& out) const noexcept {
        out.clear();
        std::string_view rest = body_;
        while (!rest.empty()) {
            const std::expected<Utf8Char, JsonRefusal> c = detail::json_take_char(rest);
            if (!c || !out.append(c->view())) {
                out.clear();
                return false;
            }
        }
        return true;
    }

    friend bool operator==(const JsonText& a, const JsonText& b) noexcept {
        std::string_view left = a.body_;
        std::string_view right = b.body_;
        while (!left.empty() && !right.empty()) {
            const std::expected<Utf8Char, JsonRefusal> x = detail::json_take_char(left);
            const std::expected<Utf8Char, JsonRefusal> y = detail::json_take_char(right);
            if (!x || !y || !(*x == *y))
                return false;
        }
        return left.empty() && right.empty();
    }

private:
    friend class JsonValue;
    friend class JsonMembers;
    template <std::size_t kDepth>
    friend std::expected<void, JsonRefusal> detail::json_check(std::string_view rest) noexcept;

    constexpr explicit JsonText(std::string_view body) noexcept : body_(body) {}

    std::string_view body_{};
};

}
