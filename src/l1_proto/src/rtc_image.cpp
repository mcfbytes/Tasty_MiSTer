// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/rtc_image.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mister::proto {

std::array<hal::LinkWord, 4> RtcImage::rtc_words() const noexcept {
    std::array<hal::LinkWord, 4> words{};
    for (std::size_t i = 0; i < words.size(); ++i) {
        words[i] = hal::LinkWord::load_le(
            std::span<const std::uint8_t>(rtc)
                .subspan(sizeof(hal::LinkWord) * i)
                .first<sizeof(hal::LinkWord)>()
        );
    }
    return words;
}

std::array<hal::LinkWord, 2> RtcImage::stamp_words() const noexcept {
    const hal::LinkHalves halves = hal::LinkHalves::of(stamp);
    return {halves.low, halves.high};
}

}
