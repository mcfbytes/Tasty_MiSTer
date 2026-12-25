// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <iterator>
#include <optional>
#include <string_view>

#include "infra/json_lex.h"
#include "infra/json_value.h"
#include "infra/seat.h"

namespace mister::infra {

class JsonElements {
    TASTY_SEAT_EXEMPT(component);

public:
    class Iterator {
    public:
        [[nodiscard]] const JsonValue& operator*() const noexcept { return *at_; }

        [[nodiscard]] const JsonValue* operator->() const noexcept { return &*at_; }

        Iterator& operator++() noexcept {
            step();
            return *this;
        }

        [[nodiscard]] bool operator==(std::default_sentinel_t) const noexcept { return !at_; }

    private:
        friend class JsonElements;

        explicit Iterator(std::string_view rest) noexcept : rest_(rest) { step(); }

        void step() noexcept {
            rest_ = detail::json_skip_space(rest_);
            if (rest_.starts_with(',')) {
                rest_.remove_prefix(1);
                rest_ = detail::json_skip_space(rest_);
            }
            if (rest_.empty() || rest_.front() == ']') {
                at_.reset();
                return;
            }
            const std::string_view value = detail::json_value_at(rest_);
            rest_.remove_prefix(value.size());
            at_.emplace(JsonValue{value});
        }

        std::string_view rest_;
        std::optional<JsonValue> at_{};
    };

    [[nodiscard]] Iterator begin() const noexcept { return Iterator{body_}; }

    [[nodiscard]] static std::default_sentinel_t end() noexcept { return std::default_sentinel; }

private:
    friend class JsonValue;

    explicit JsonElements(std::string_view body) noexcept : body_(body) {}

    std::string_view body_;
};

inline std::optional<JsonElements> JsonValue::elements() const noexcept {
    if (kind() != JsonKind::Array)
        return std::nullopt;
    std::string_view body = text_;
    body.remove_prefix(1);
    return JsonElements{body};
}

}
