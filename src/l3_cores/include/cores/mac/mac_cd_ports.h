// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "cores/mac/cd_sample.h"
#include "cores/mac/mac_cd_gain.h"
#include "svc/disc/track.h"

namespace mister::cores::mac {

struct MacCdPort {
    std::byte source{};
    std::byte volume{};

    static constexpr std::byte kLeft{0x01};
    static constexpr std::byte kRight{0x02};

    static constexpr std::size_t kStereoBytes = 2 * CdSample::kBytes;

    [[nodiscard]] constexpr MacCdGain gain() const noexcept { return MacCdGain::of(volume); }

    [[nodiscard]] constexpr CdSample pick(
        std::span<const std::byte, kStereoBytes> disc
    ) const noexcept {
        if (source == kLeft)
            return CdSample::of_le(disc.first<CdSample::kBytes>());
        return source == kRight ? CdSample::of_le(disc.last<CdSample::kBytes>()) : CdSample{};
    }

    friend constexpr bool operator==(MacCdPort, MacCdPort) = default;
};

struct MacCdPorts {
    MacCdPort left{.source = MacCdPort::kLeft, .volume = std::byte{0xFF}};
    MacCdPort right{.source = MacCdPort::kRight, .volume = std::byte{0xFF}};

    [[nodiscard]] constexpr std::array<std::byte, 4> bytes() const noexcept {
        return {left.source, left.volume, right.source, right.volume};
    }

    constexpr void scale(std::span<std::byte, svc::disc::kRawFrameBytes> pcm) const noexcept {
        constexpr std::size_t kStereo = MacCdPort::kStereoBytes;
        const MacCdGain left_gain = left.gain();
        const MacCdGain right_gain = right.gain();
        for (std::size_t at = 0; at < pcm.size(); at += kStereo) {
            const std::span<std::byte, kStereo> pair = pcm.subspan(at).first<kStereo>();
            const CdSample to_left = left_gain.scaled(left.pick(pair));
            const CdSample to_right = right_gain.scaled(right.pick(pair));
            to_left.store_le(pair.first<CdSample::kBytes>());
            to_right.store_le(pair.last<CdSample::kBytes>());
        }
    }

    friend constexpr bool operator==(MacCdPorts, MacCdPorts) = default;
};

}
