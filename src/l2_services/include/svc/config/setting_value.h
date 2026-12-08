// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

#include "infra/fixed_str.h"
#include "svc/config/setting_number.h"

namespace mister::svc {

using SettingValueText = infra::FixedStr<1024, infra::StrFit::Reject>;

inline constexpr std::size_t kSettingValueTextMax = SettingValueText::kCapacity;

class SettingValue {
public:
    enum class Kind : std::uint8_t { Number, Text, kCount };

    constexpr SettingValue() noexcept = default;

    [[nodiscard]] static constexpr SettingValue number(SettingNumber n) noexcept {
        SettingValue v;
        v.kind_ = Kind::Number;
        v.number_ = n;
        return v;
    }

    [[nodiscard]] static constexpr std::optional<SettingValue> text(
        std::string_view text
    ) noexcept {
        SettingValue v;
        v.kind_ = Kind::Text;
        if (!v.text_.assign(text))
            return std::nullopt;
        return v;
    }

    [[nodiscard]] constexpr Kind kind() const noexcept { return kind_; }

    [[nodiscard]] constexpr std::optional<SettingNumber> as_number() const noexcept {
        if (kind_ != Kind::Number)
            return std::nullopt;
        return number_;
    }

    [[nodiscard]] constexpr std::optional<std::string_view> as_text() const noexcept {
        if (kind_ != Kind::Text)
            return std::nullopt;
        return text_.view();
    }

    friend constexpr bool operator==(const SettingValue&, const SettingValue&) = default;

private:
    Kind kind_ = Kind::Number;
    std::uint8_t pad_[3]{};
    SettingNumber number_{};
    SettingValueText text_{};
};

static_assert(std::is_trivially_copyable_v<SettingValue>);
static_assert(std::has_unique_object_representations_v<SettingValue>);
static_assert(sizeof(SettingValue) == 1036 && alignof(SettingValue) == 4);

}
