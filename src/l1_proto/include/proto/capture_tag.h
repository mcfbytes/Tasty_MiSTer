// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

namespace mister::proto {

struct CaptureTag {
    std::uint8_t v = 0;
    static const CaptureTag kLast;

    [[nodiscard]] constexpr CaptureTag next() const noexcept;

    template <class Decode>
    [[nodiscard]] constexpr decltype(auto) decoded(Decode&& decode) const noexcept {
        return decode(v);
    }

    friend constexpr bool operator==(CaptureTag, CaptureTag) = default;
};

inline constexpr CaptureTag CaptureTag::kLast{15};

constexpr CaptureTag CaptureTag::next() const noexcept {
    return CaptureTag{static_cast<std::uint8_t>((v + 1u) % (kLast.v + 1u))};
}

static_assert(sizeof(CaptureTag) == 1 && std::is_trivially_copyable_v<CaptureTag>);
static_assert(CaptureTag::kLast.next() == CaptureTag{}, "the tag wraps");

}
