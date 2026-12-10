// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "infra/enum_set.h"
#include "infra/seat.h"

namespace mister::ui {

struct PageContext;

enum class PrivateKind : std::uint8_t {
    WifiName,
    Bssid,
    MacAddress,
    BtName,
    BtAddress,
    ControllerSerial,
    GlobalAddress,
    kCount,
};

class PrivacyMask {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] static constexpr PrivacyMask of(bool streaming_privacy) noexcept {
        PrivacyMask out;
        if (streaming_privacy)
            out.masked_ = infra::EnumSet<PrivateKind>::all();
        return out;
    }

    [[nodiscard]] constexpr bool masks(PrivateKind kind) const noexcept {
        return masked_.contains(kind);
    }

    [[nodiscard]] std::string shown(PrivateKind kind, std::string_view text, bool revealed) const;

private:
    infra::EnumSet<PrivateKind> masked_{};
};

[[nodiscard]] PrivacyMask privacy_mask_of(const PageContext& ctx);

[[nodiscard]] std::string masked_text(std::string_view text);

}
