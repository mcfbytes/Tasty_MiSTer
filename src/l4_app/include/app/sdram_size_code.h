// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/sdram_cfg.h"
#include "proto/types.h"

namespace mister::app {

inline constexpr proto::OsdMask kSdramCookieMeasured = proto::kSdramPresent;

enum class SdramSizeCode : std::uint8_t { Unwired, Mb32, Mb64, Mb128 };

[[nodiscard]] constexpr hal::SdramCfg sdram_cfg_of(SdramSizeCode code) noexcept {
    return hal::SdramCfg{static_cast<std::uint16_t>(code)};
}

[[nodiscard]] constexpr SdramSizeCode sdram_size_code(proto::OsdMask osd_mask) noexcept {
    const proto::OsdMask size = osd_mask.only(proto::kSdramSizeBits);
    if (size == proto::kSdramSize128)
        return SdramSizeCode::Mb128;
    if (size == proto::kSdramSize64)
        return SdramSizeCode::Mb64;
    if (size == proto::kSdramSize32)
        return SdramSizeCode::Mb32;
    return SdramSizeCode::Unwired;
}

static_assert(
    sdram_size_code(proto::OsdMask{7}) == SdramSizeCode::Mb128
    && sdram_size_code(proto::OsdMask{3}) == SdramSizeCode::Mb64
    && sdram_size_code(proto::OsdMask{1}) == SdramSizeCode::Mb32
    && sdram_size_code(proto::OsdMask{0}) == SdramSizeCode::Unwired
    && sdram_size_code(proto::OsdMask{2}) == SdramSizeCode::Unwired
    && sdram_size_code(proto::OsdMask{4}) == SdramSizeCode::Unwired
    && sdram_size_code(proto::OsdMask{5}) == SdramSizeCode::Unwired
    && sdram_size_code(proto::OsdMask{6}) == SdramSizeCode::Unwired
);
static_assert(
    sdram_cfg_of(SdramSizeCode::Mb128) == hal::SdramCfg{3}
    && sdram_cfg_of(SdramSizeCode::Mb64) == hal::SdramCfg{2}
    && sdram_cfg_of(SdramSizeCode::Mb32) == hal::SdramCfg{1}
    && proto::OsdMask{sdram_cfg_of(SdramSizeCode::Unwired).cookie()} == kSdramCookieMeasured
);
static_assert(!kSdramCookieMeasured.intersects(proto::kSdramSizeBits));

[[nodiscard]] constexpr SdramSizeCode sdram_code_of(proto::MemSizeCookie told) noexcept {
    const hal::SdramCfg size = told.size_code();
    for (const SdramSizeCode code :
         {SdramSizeCode::Mb32, SdramSizeCode::Mb64, SdramSizeCode::Mb128})
        if (size == sdram_cfg_of(code))
            return code;
    return SdramSizeCode::Unwired;
}

[[nodiscard]] constexpr std::optional<proto::FileSize> sdram_limit_of(
    SdramSizeCode code,
    bool second_module
) noexcept {
    if (second_module)
        return std::nullopt;
    switch (code) {
        case SdramSizeCode::Mb128:
            return std::nullopt;
        case SdramSizeCode::Mb64:
            return proto::FileSize{0x400'0000};
        case SdramSizeCode::Mb32:
            return proto::FileSize{0x200'0000};
        case SdramSizeCode::Unwired:
            break;
    }
    return proto::FileSize{};
}

static_assert(
    sdram_code_of(proto::MemSizeCookie{0x8003}) == SdramSizeCode::Mb128
    && sdram_code_of(proto::MemSizeCookie{0x8001}) == SdramSizeCode::Mb32
    && sdram_code_of(proto::MemSizeCookie{}) == SdramSizeCode::Unwired
);
static_assert(
    !sdram_limit_of(SdramSizeCode::Mb128, false)
    && !sdram_limit_of(SdramSizeCode::Unwired, true)
    && sdram_limit_of(SdramSizeCode::Mb64, false) == proto::FileSize{0x400'0000}
    && sdram_limit_of(SdramSizeCode::Mb32, false) == proto::FileSize{0x200'0000}
    && sdram_limit_of(SdramSizeCode::Unwired, false) == proto::FileSize{}
);

[[nodiscard]] constexpr hal::SdramCfg next_sdram_phase(proto::MemSizeCookie held) noexcept {
    constexpr std::uint16_t kPhaseTrial = 0x4000;
    constexpr std::uint16_t kCell = 0x7FFF;
    if ((held.v & kPhaseTrial) == 0)
        return hal::SdramCfg{kPhaseTrial};
    return hal::SdramCfg{static_cast<std::uint16_t>((held.v + 1u) & kCell)};
}

static_assert(
    next_sdram_phase(proto::MemSizeCookie{0x8003}) == hal::SdramCfg{0x4000}
    && next_sdram_phase(proto::MemSizeCookie{}) == hal::SdramCfg{0x4000}
    && next_sdram_phase(proto::MemSizeCookie{0xC000}) == hal::SdramCfg{0x4001}
    && next_sdram_phase(proto::MemSizeCookie{0xC0FF}) == hal::SdramCfg{0x4100}
);

}
