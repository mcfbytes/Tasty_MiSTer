// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

#include "infra/inplace_vector.h"
#include "infra/json_lex.h"
#include "infra/json_text.h"

namespace mister::infra {

inline constexpr std::size_t kJsonMaxMembers = 16;

namespace detail {

enum class JsonExpect : std::uint8_t { Value, MemberOrClose, Member, ElementOrClose, CommaOrClose };

struct JsonFrame {
    bool object = false;
    InplaceVector<JsonText, kJsonMaxMembers> keys{};
};

template <std::size_t kDepth>
std::expected<void, JsonRefusal> json_check(std::string_view rest) noexcept {
    InplaceVector<JsonFrame, kDepth> open;
    JsonExpect want = JsonExpect::Value;
    for (;;) {
        rest = json_skip_space(rest);
        if (rest.empty())
            return std::unexpected(JsonRefusal::Syntax);
        const char c = rest.front();
        const bool closes = (want == JsonExpect::MemberOrClose && c == '}')
            || (want == JsonExpect::ElementOrClose && c == ']')
            || (want == JsonExpect::CommaOrClose
                && c == (open[open.size() - 1].object ? '}' : ']'));
        if (closes) {
            rest.remove_prefix(1);
            open.pop_back();
            if (open.empty())
                break;
            want = JsonExpect::CommaOrClose;
            continue;
        }
        if (want == JsonExpect::CommaOrClose) {
            if (c != ',')
                return std::unexpected(JsonRefusal::Syntax);
            rest.remove_prefix(1);
            want = open[open.size() - 1].object ? JsonExpect::Member : JsonExpect::Value;
            continue;
        }
        if (want == JsonExpect::Member || want == JsonExpect::MemberOrClose) {
            if (c != '"')
                return std::unexpected(JsonRefusal::Syntax);
            rest.remove_prefix(1);
            const std::expected<std::string_view, JsonRefusal> body = json_take_string(rest);
            if (!body)
                return std::unexpected(body.error());
            const JsonText key{*body};
            auto& keys = open[open.size() - 1].keys;
            for (const JsonText& seen : keys) {
                if (seen == key)
                    return std::unexpected(JsonRefusal::DuplicateKey);
            }
            if (keys.try_push_back(key) == nullptr)
                return std::unexpected(JsonRefusal::Members);
            rest = json_skip_space(rest);
            if (!rest.starts_with(':'))
                return std::unexpected(JsonRefusal::Syntax);
            rest.remove_prefix(1);
            want = JsonExpect::Value;
            continue;
        }
        if (c == '{' || c == '[') {
            const bool object = c == '{';
            if (open.try_push_back(JsonFrame{object, {}}) == nullptr) {
                return std::unexpected(JsonRefusal::Depth);
            }
            rest.remove_prefix(1);
            want = object ? JsonExpect::MemberOrClose : JsonExpect::ElementOrClose;
            continue;
        }
        if (c == '"') {
            rest.remove_prefix(1);
            const std::expected<std::string_view, JsonRefusal> body = json_take_string(rest);
            if (!body)
                return std::unexpected(body.error());
        } else if (c == '-' || json_digit(c)) {
            const std::expected<std::string_view, JsonRefusal> number = json_take_integer(rest);
            if (!number)
                return std::unexpected(number.error());
        } else if (rest.starts_with("true")) {
            rest.remove_prefix(std::string_view{"true"}.size());
        } else if (rest.starts_with("false")) {
            rest.remove_prefix(std::string_view{"false"}.size());
        } else if (rest.starts_with("null")) {
            rest.remove_prefix(std::string_view{"null"}.size());
        } else {
            return std::unexpected(JsonRefusal::Syntax);
        }
        if (open.empty())
            break;
        want = JsonExpect::CommaOrClose;
    }
    if (!json_skip_space(rest).empty())
        return std::unexpected(JsonRefusal::Syntax);
    return {};
}

}

}
