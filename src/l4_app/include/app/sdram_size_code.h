// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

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
