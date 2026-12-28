// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>

#include "svc/video/adv7513_reg_write.h"

namespace mister::svc::video {
struct Modeline;
}

namespace mister::svc::video::adv7513 {

struct InitOptions;

inline constexpr std::size_t kInitTableSize = 51;
inline constexpr std::size_t kAudioTableSize = 13;

std::array<RegWrite, kInitTableSize> init_table(const InitOptions& o);

std::array<RegWrite, kAudioTableSize> audio_table(const InitOptions& o);

std::array<RegWrite, 3> mode_table(const svc::video::Modeline& m, bool direct_video_menu);

RegWrite power(bool on);

}
