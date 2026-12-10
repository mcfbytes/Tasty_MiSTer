// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "svc/video/adv7513_init_options.h"
#include "svc/video/adv7513_reg_write.h"
#include "svc/video/adv7513_spare_packet.h"
#include "svc/video/hdr_levels.h"
#include "svc/video/picture_knobs.h"

namespace mister::svc::video {

inline constexpr std::size_t kCscWrites = 28;
using CscTable = std::array<adv7513::RegWrite, kCscWrites>;

[[nodiscard]] CscTable csc_table(
    const PictureKnobs& knobs,
    const adv7513::InitOptions& init
) noexcept;

[[nodiscard]] std::optional<adv7513::SparePacket> hdr_infoframe(
    adv7513::HdrMode hdr,
    HdrLevels levels
) noexcept;

struct PictureRegs {
    CscTable csc{};
    std::optional<adv7513::SparePacket> hdr{};
    friend bool operator==(const PictureRegs&, const PictureRegs&) = default;
};

[[nodiscard]] PictureRegs picture_regs(
    const PictureKnobs& knobs,
    const adv7513::InitOptions& init
) noexcept;

}
