// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/keyboard_rules.h"
#include "svc/input/vid_pid_key.h"
#include "svc/types.h"

namespace mister::svc::input {

struct ButtonMap;
class MapStore;
struct DeviceIdentity;
struct DeviceFacts;

struct KeyRemap {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kCodes = 256;
    std::array<std::uint8_t, kCodes> to{};

    [[nodiscard]] std::optional<EvdevCode> target(EvdevCode from) const noexcept;

    struct Refresh {
        EvdevCode from{};
        EvdevCode to{};
    };

    [[nodiscard]] bool set(Refresh entry) noexcept;
    void clear(EvdevCode from) noexcept;
    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] static Ex<KeyRemap> decode(const ButtonMap& map);
    [[nodiscard]] ButtonMap encode() const;
    friend constexpr bool operator==(const KeyRemap&, const KeyRemap&) = default;
};

[[nodiscard]] std::optional<KeyRemap> load_key_remap(
    const MapStore& maps,
    const DeviceIdentity& id
);

class KeyLayer {
    TASTY_SEAT_EXEMPT(component);

public:
    void bind(
        const KeyboardRules& rules,
        const DeviceFacts& facts,
        std::optional<KeyRemap> remap
    ) noexcept;

    [[nodiscard]] EvdevCode translate(EvdevCode code, bool pressed) noexcept;

    [[nodiscard]] bool keyrah() const noexcept { return keyrah_; }

    [[nodiscard]] bool remapped() const noexcept { return remap_.has_value(); }

    [[nodiscard]] bool rewrites() const noexcept {
        return remap_ || keyrah_ || menu_as_rgui_ || shift_code_;
    }

    [[nodiscard]] EvdevCode source_of(EvdevCode translated) const noexcept;

    [[nodiscard]] bool menu_tapped() const noexcept { return menu_tap_; }

private:
    enum class Fn : std::uint8_t { Up, Held, Used };
    [[nodiscard]] EvdevCode keyrah_translate_(EvdevCode code, bool pressed) noexcept;

    std::optional<KeyRemap> remap_{};
    bool keyrah_ = false;
    bool menu_as_rgui_ = false;
    std::span<const KeyRemap::Refresh> device_swaps_{};
    std::optional<EvdevCode> shift_code_{};
    bool shifted_ = false;
    Fn fn_ = Fn::Up;
    bool menu_tap_ = false;
    std::array<EvdevCode, KeyRemap::kCodes> made_from_{};
};

}
