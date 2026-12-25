// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>
#include <iterator>
#include <optional>
#include <string_view>

#include "infra/json_lex.h"
#include "infra/json_text.h"
#include "infra/json_value.h"
#include "infra/seat.h"

namespace mister::infra {

struct JsonMember {
    JsonText key;
    JsonValue value;
};

class JsonMembers {
    TASTY_SEAT_EXEMPT(component);

public:
    class Iterator {
    public:
        [[nodiscard]] const JsonMember& operator*() const noexcept { return *at_; }

        [[nodiscard]] const JsonMember* operator->() const noexcept { return &*at_; }

        Iterator& operator++() noexcept {
            step();
            return *this;
        }

        [[nodiscard]] bool operator==(std::default_sentinel_t) const noexcept { return !at_; }

    private:
        friend class JsonMembers;

        explicit Iterator(std::string_view rest) noexcept : rest_(rest) { step(); }

        void step() noexcept {
            rest_ = detail::json_skip_space(rest_);
            if (rest_.starts_with(',')) {
                rest_.remove_prefix(1);
                rest_ = detail::json_skip_space(rest_);
            }
            if (!rest_.starts_with('"')) {
                at_.reset();
                return;
            }
            rest_.remove_prefix(1);
            const std::expected<std::string_view, JsonRefusal> key = detail::json_take_string(
                rest_
            );
            rest_ = detail::json_skip_space(rest_);
            if (!key || !rest_.starts_with(':')) {
                at_.reset();
                return;
            }
            rest_.remove_prefix(1);
            rest_ = detail::json_skip_space(rest_);
            const std::string_view value = detail::json_value_at(rest_);
            rest_.remove_prefix(value.size());
            at_.emplace(JsonMember{JsonText{*key}, JsonValue{value}});
        }

        std::string_view rest_;
        std::optional<JsonMember> at_{};
    };

    [[nodiscard]] Iterator begin() const noexcept { return Iterator{body_}; }

    [[nodiscard]] static std::default_sentinel_t end() noexcept { return std::default_sentinel; }

    [[nodiscard]] std::optional<JsonValue> find(std::string_view key) const noexcept {
        for (Iterator it = begin(); it != end(); ++it) {
            if (it->key.equals(key))
                return it->value;
        }
        return std::nullopt;
    }

private:
    friend class JsonValue;

    explicit JsonMembers(std::string_view body) noexcept : body_(body) {}

    std::string_view body_;
};

inline std::optional<JsonMembers> JsonValue::members() const noexcept {
    if (kind() != JsonKind::Object)
        return std::nullopt;
    std::string_view body = text_;
    body.remove_prefix(1);
    return JsonMembers{body};
}

}
