// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "cores/x86/cmos_checksum.h"
#include "cores/x86/cmos_register.h"

namespace mister::cores::x86 {

struct CmosMemory {
    std::uint16_t v = 0;

    struct At {
        CmosRegister low{};
        CmosRegister high{};
    };

    [[nodiscard]] static constexpr CmosMemory of(const X86CmosImage& image, At at) noexcept {
        constexpr unsigned kByteBits = 8;
        return CmosMemory{static_cast<std::uint16_t>(
            (std::to_integer<unsigned>(image[at.high]) << kByteBits)
            | std::to_integer<unsigned>(image[at.low])
        )};
    }

    friend constexpr bool operator==(CmosMemory, CmosMemory) = default;
};

inline constexpr CmosMemory kPcAtBaseMemory{640};

inline constexpr auto kPcAtExtendedMemory = std::to_array<CmosMemory>(
    {{384}, {1408}, {3456}, {7552}, {15232}, {15356}}
);

[[nodiscard]] constexpr bool plausible_cmos(const X86CmosImage& read) noexcept {
    const CmosMemory extended = CmosMemory::of(
        read,
        {.low = cmos::kExtMemLow, .high = cmos::kExtMemHigh}
    );
    return CmosMemory::of(read, {.low = cmos::kBaseMemLow, .high = cmos::kBaseMemHigh})
        == kPcAtBaseMemory
        && extended == CmosMemory::of(read, {.low = cmos::kExtMemLow2, .high = cmos::kExtMemHigh2})
        && std::ranges::contains(kPcAtExtendedMemory, extended);
}

[[nodiscard]] constexpr bool same_cmos(const X86CmosImage& a, const X86CmosImage& b) noexcept {
    return std::ranges::equal(a, b);
}

[[nodiscard]] constexpr X86CmosImage without_clock(X86CmosImage image) noexcept {
    for (CmosRegister reg{}; reg < cmos::kConfigFirst; reg += CmosRegisterCount{1})
        image[reg] = std::byte{};
    return image;
}

[[nodiscard]] constexpr X86CmosImage restored_cmos(
    X86CmosImage composed,
    const X86CmosImage& kept
) noexcept {
    for (CmosRegister reg = cmos::kConfigFirst; infra::affine::in_bounds(kCmosRegisters, reg);
         reg += CmosRegisterCount{1})
        composed[reg] = kept[reg];
    CmosChecksum::of(composed).store(composed);
    return composed;
}

}
