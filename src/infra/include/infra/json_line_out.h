// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "infra/byte_count.h"
#include "infra/decimal_text.h"
#include "infra/json_in.h"
#include "infra/json_name.h"
#include "infra/seat.h"
#include "infra/utf8_seq.h"

namespace mister::infra {

class JsonLineOut {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr ByteCount kCapacity = kJsonMaxServerLine;

    void begin_object() noexcept { open_('{'); }

    void begin_object(JsonName key) noexcept {
        key_(key);
        put_('{');
        comma_ = false;
    }

    void end_object() noexcept { close_('}'); }

    void begin_array(JsonName key) noexcept {
        key_(key);
        put_('[');
        comma_ = false;
    }

    void end_array() noexcept { close_(']'); }

    void str(JsonName key, std::string_view v) noexcept {
        key_(key);
        quoted_(v);
    }

    template <std::integral I>
        requires(!std::same_as<I, bool>)
    void integer(JsonName key, I v) noexcept {
        key_(key);
        put_(DecimalText{v}.view());
        comma_ = true;
    }

    void integer(JsonName key, JsonInteger v) noexcept { digits(key, v.text()); }

    void digits(JsonName key, const DecimalText& number) noexcept {
        key_(key);
        put_(number.view());
        comma_ = true;
    }

    void boolean(JsonName key, bool v) noexcept {
        key_(key);
        put_(v ? std::string_view{"true"} : std::string_view{"false"});
        comma_ = true;
    }

    void null(JsonName key) noexcept {
        key_(key);
        put_(std::string_view{"null"});
        comma_ = true;
    }

    void echo(JsonName key, const JsonValue& value) noexcept {
        key_(key);
        put_(value.raw());
        comma_ = true;
    }

    void elem_str(std::string_view v) noexcept {
        separate_();
        quoted_(v);
    }

    template <std::integral I>
        requires(!std::same_as<I, bool>)
    void elem_integer(I v) noexcept {
        elem_digits_(DecimalText{v});
    }

    void elem_integer(JsonInteger v) noexcept { elem_digits_(v.text()); }

    [[nodiscard]] bool overflowed() const noexcept { return overflow_; }

    [[nodiscard]] std::string_view view() const noexcept { return text_of_(len_); }

    [[nodiscard]] std::string_view take_line() noexcept {
        if (overflow_)
            return std::string_view{""};
        constexpr ByteCount kNewline{1};
        len_.past_in(std::span<char>{buf_}).front() = '\n';
        return text_of_(len_ + kNewline);
    }

    void clear() noexcept {
        len_ = ByteCount{};
        comma_ = false;
        overflow_ = false;
    }

private:
    [[nodiscard]] std::string_view text_of_(ByteCount n) const noexcept {
        const std::span<const char> text = n.first_in(std::span<const char>{buf_});
        return std::string_view{text.data(), text.size()};
    }

    void separate_() noexcept {
        if (comma_)
            put_(',');
    }

    void open_(char bracket) noexcept {
        separate_();
        put_(bracket);
        comma_ = false;
    }

    void close_(char bracket) noexcept {
        put_(bracket);
        comma_ = true;
    }

    void elem_digits_(const DecimalText& number) noexcept {
        separate_();
        put_(number.view());
        comma_ = true;
    }

    void key_(JsonName key) noexcept {
        separate_();
        put_('"');
        put_(key.view());
        put_(std::string_view{"\":"});
    }

    void put_(char c) noexcept { put_(std::string_view{&c, 1}); }

    void put_(std::string_view s) noexcept {
        if (overflow_)
            return;
        const ByteCount more{s.size()};
        if (more > kCapacity - len_) {
            overflow_ = true;
            return;
        }
        std::ranges::copy(s, len_.past_in(std::span<char>{buf_}).begin());
        len_ += more;
    }

    void quoted_(std::string_view v) noexcept {
        put_('"');
        while (!v.empty()) {
            const std::optional<std::string_view> head = utf8_head(v);
            if (!head)
                break;
            if (head->empty()) {
                put_(Utf8Char::of(U'\uFFFD').view());
                v.remove_prefix(1);
                continue;
            }
            if (head->size() == 1) {
                escaped_(head->front());
            } else {
                put_(*head);
            }
            v.remove_prefix(head->size());
        }
        put_('"');
        comma_ = true;
    }

    void escaped_(char c) noexcept {
        switch (c) {
            case '"':
                put_(std::string_view{"\\\""});
                return;
            case '\\':
                put_(std::string_view{"\\\\"});
                return;
            case '\b':
                put_(std::string_view{"\\b"});
                return;
            case '\f':
                put_(std::string_view{"\\f"});
                return;
            case '\n':
                put_(std::string_view{"\\n"});
                return;
            case '\r':
                put_(std::string_view{"\\r"});
                return;
            case '\t':
                put_(std::string_view{"\\t"});
                return;
            default:
                break;
        }
        constexpr std::size_t kFirstPrintable = ' ';
        constexpr std::size_t kNibbleBits = 4;
        constexpr std::size_t kNibbleMask = 0xF;
        constexpr std::string_view kHex = "0123456789abcdef";
        const std::size_t byte = static_cast<unsigned char>(c);
        if (byte >= kFirstPrintable) {
            put_(c);
            return;
        }
        put_(std::string_view{"\\u00"});
        put_(kHex[byte >> kNibbleBits]);
        put_(kHex[byte & kNibbleMask]);
    }

    std::array<char, kCapacity.size() + 1> buf_{};
    ByteCount len_{};
    bool comma_ = false;
    bool overflow_ = false;
};

}
