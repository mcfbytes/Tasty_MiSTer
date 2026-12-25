// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/input.h>

#include <bitset>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/decimal_text.h"
#include "infra/seat.h"
#include "svc/types.h"

namespace mister::svc::input {

struct SdlNumber {
    std::uint16_t v = 0;

    [[nodiscard]] static std::optional<SdlNumber> parse(std::string_view digits) noexcept;

    [[nodiscard]] std::optional<EvdevCode> pick(std::span<const EvdevCode> codes) const noexcept;

    [[nodiscard]] static std::optional<SdlNumber> of(
        EvdevCode code,
        std::span<const EvdevCode> codes
    ) noexcept;

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(SdlNumber, SdlNumber) = default;
};

class DeviceIndexMaps {
    TASTY_SEAT_EXEMPT(component);

public:
    using KeyBits = std::bitset<KEY_CNT>;
    using AbsBits = std::bitset<ABS_CNT>;

    DeviceIndexMaps() = default;
    [[nodiscard]] static DeviceIndexMaps of(const KeyBits& keys, const AbsBits& abs);

    [[nodiscard]] std::optional<EvdevCode> button(SdlNumber n) const noexcept {
        return n.pick(buttons_);
    }

    [[nodiscard]] std::optional<EvdevCode> axis(SdlNumber n) const noexcept {
        return n.pick(axes_);
    }

    [[nodiscard]] std::optional<SdlNumber> button_number(EvdevCode code) const noexcept {
        return SdlNumber::of(code, buttons_);
    }

    [[nodiscard]] std::optional<SdlNumber> axis_number(EvdevCode code) const noexcept {
        return SdlNumber::of(code, axes_);
    }

private:
    std::vector<EvdevCode> buttons_{};
    std::vector<EvdevCode> axes_{};
};

}
