// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>

#include "svc/input/device_role.h"
#include "svc/input/held_keys.h"
#include "svc/types.h"

namespace mister::svc::input {

class JammaPanel {
public:
    [[nodiscard]] static std::optional<JammaPanel> of(DeviceRole role) noexcept;

    [[nodiscard]] EvdevCode read(EvdevCode key) const noexcept;

    [[nodiscard]] HeldKeys read(const HeldKeys& held) const noexcept;

    [[nodiscard]] HeldKeys keys_of(EvdevCode button) const noexcept;

    struct Share {
        PlayerIndex player{};
        HeldKeys buttons{};
    };

    [[nodiscard]] std::array<Share, 2> shares(const HeldKeys& held) const noexcept;

private:
    struct Sides {
        PlayerIndex first{};
        PlayerIndex second{};
    };

    constexpr JammaPanel(Sides sides, bool extras) noexcept : sides_(sides), extras_(extras) {}

    Sides sides_;
    bool extras_;
};

}
