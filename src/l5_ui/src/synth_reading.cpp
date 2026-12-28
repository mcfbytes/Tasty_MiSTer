// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/synth_reading.h"

#include <array>
#include <span>

namespace mister::ui {
namespace {

constexpr proto::OsdMask kSynth{0x06};
constexpr proto::OsdMask kSynthMt32{0x02};
constexpr proto::OsdMask kSynthSoundFont{0x04};
constexpr proto::OsdMask kRom{0x18};
constexpr proto::OsdMask kFont{0x38};

struct MaskReading {
    proto::OsdMask bits;
    std::string_view text;
};

constexpr std::array<MaskReading, 3> kRoms{
    {{{0x00}, "MT-32 v1"}, {{0x08}, "MT-32 v2"}, {{0x10}, "CM-32L"}}
};
constexpr std::array<MaskReading, 8> kFonts{
    {{{0x00}, "SoundFont 0"},
     {{0x08}, "SoundFont 1"},
     {{0x10}, "SoundFont 2"},
     {{0x18}, "SoundFont 3"},
     {{0x20}, "SoundFont 4"},
     {{0x28}, "SoundFont 5"},
     {{0x30}, "SoundFont 6"},
     {{0x38}, "SoundFont 7"}}
};

std::string_view reading_of(proto::OsdMask field, std::span<const MaskReading> readings) noexcept {
    for (const MaskReading& r : readings)
        if (r.bits == field)
            return r.text;
    return "Unknown";
}

}

std::string_view synth_reading(proto::OsdMask mask) noexcept {
    if (mask.only(kSynth) == kSynthMt32)
        return reading_of(mask.only(kRom), kRoms);
    if (mask.only(kSynth) == kSynthSoundFont)
        return reading_of(mask.only(kFont), kFonts);
    return "Unknown";
}

}
