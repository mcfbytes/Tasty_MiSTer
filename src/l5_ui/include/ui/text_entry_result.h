// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <tuple>

#include "infra/fixed_str.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "os/connect/passkey.h"
#include "os/connect/passphrase.h"
#include "os/connect/pin_code.h"
#include "os/connect/ssid.h"

namespace mister::ui {

struct TextEntryResult {
    TASTY_SEAT_RESIDENT(Ui);

    enum class Kind : std::uint8_t {
        Passphrase,
        Ssid,
        Passkey,
        Pin,
        Search,
        kCount,
    };

    struct Passphrase {
        static constexpr Kind kKind = Kind::Passphrase;
        os::connect::Passphrase value{};
    };

    struct Ssid {
        static constexpr Kind kKind = Kind::Ssid;
        os::connect::Ssid value{};
    };

    struct Passkey {
        static constexpr Kind kKind = Kind::Passkey;
        os::connect::Passkey value = os::connect::Passkey::zero();
    };

    struct Pin {
        static constexpr Kind kKind = Kind::Pin;
        os::connect::PinCode value{};
    };

    struct Search {
        static constexpr Kind kKind = Kind::Search;
        static constexpr std::size_t kTextMax = 32;
        infra::FixedStr<kTextMax, infra::StrFit::Clip> text{};
    };

    using Alternatives = std::tuple<Passphrase, Ssid, Passkey, Pin, Search>;

    static constexpr std::size_t kStoreAlign = std::max(
        {alignof(Passphrase), alignof(Ssid), alignof(Passkey), alignof(Pin), alignof(Search)}
    );
    static constexpr std::size_t kStore = (std::max(
                                               {sizeof(Passphrase),
                                                sizeof(Ssid),
                                                sizeof(Passkey),
                                                sizeof(Pin),
                                                sizeof(Search)}
                                           )
                                           + kStoreAlign
                                           - 1)
        / kStoreAlign
        * kStoreAlign;

    Kind kind = Kind::Passphrase;
    std::array<std::byte, 3> pad_{};
    alignas(kStoreAlign) std::array<std::byte, kStore> store{};
};

static_assert(
    infra::MessageSum<TextEntryResult> && infra::alternatives_are_total<TextEntryResult>()
);

inline void scrub(TextEntryResult& result) noexcept {
    explicit_bzero(&result, sizeof(result));
}

}
