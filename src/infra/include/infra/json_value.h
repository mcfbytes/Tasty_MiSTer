// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

#include "infra/json_integer.h"
#include "infra/json_lex.h"
#include "infra/json_text.h"
#include "infra/parse_int.h"
#include "infra/seat.h"

namespace mister::infra {

enum class JsonSide : std::uint8_t { Client, Server };

class JsonValue;
template <JsonSide kFrom>
[[nodiscard]] std::expected<JsonValue, JsonRefusal> read_json(std::string_view line) noexcept;

enum class JsonKind : std::uint8_t { Object, Array, String, Integer, Bool, Null };

class JsonMembers;
class JsonElements;

class JsonValue {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] JsonKind kind() const noexcept {
        switch (text_.front()) {
            case '{':
                return JsonKind::Object;
            case '[':
                return JsonKind::Array;
            case '"':
                return JsonKind::String;
            case 't':
            case 'f':
                return JsonKind::Bool;
            case 'n':
                return JsonKind::Null;
            default:
                return JsonKind::Integer;
        }
    }

    [[nodiscard]] std::optional<JsonInteger> integer() const noexcept {
        if (kind() != JsonKind::Integer)
            return std::nullopt;
        const std::optional<std::int64_t> value = parse_int<std::int64_t>(text_);
        if (!value)
            return std::nullopt;
        return JsonInteger{*value};
    }

    [[nodiscard]] std::optional<bool> boolean() const noexcept {
        if (kind() != JsonKind::Bool)
            return std::nullopt;
        return text_.front() == 't';
    }

    [[nodiscard]] bool is_null() const noexcept { return kind() == JsonKind::Null; }

    [[nodiscard]] std::optional<JsonText> text() const noexcept {
        if (kind() != JsonKind::String)
            return std::nullopt;
        std::string_view body = text_;
        body.remove_prefix(1);
        body.remove_suffix(1);
        return JsonText{body};
    }

    [[nodiscard]] std::optional<JsonMembers> members() const noexcept;
    [[nodiscard]] std::optional<JsonElements> elements() const noexcept;

    [[nodiscard]] std::string_view raw() const noexcept { return text_; }

private:
    friend class JsonMembers;
    friend class JsonElements;
    template <JsonSide kFrom>
    friend std::expected<JsonValue, JsonRefusal> read_json(std::string_view line) noexcept;

    constexpr explicit JsonValue(std::string_view bytes) noexcept : text_(bytes) {}

    std::string_view text_;
};

}
