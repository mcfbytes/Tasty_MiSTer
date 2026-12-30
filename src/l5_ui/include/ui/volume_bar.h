// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <string>

#include "proto/types.h"

namespace mister::app {
class AudioPump;
}

namespace mister::ui {

inline constexpr std::chrono::milliseconds kVolumeWindowShown{1000};

struct VolumeCuts {
    proto::Attenuation core{};
    proto::Attenuation own{};
};

[[nodiscard]] std::string volume_bar(VolumeCuts cuts);

[[nodiscard]] std::string master_volume_bar(const app::AudioPump& audio);

[[nodiscard]] std::string volume_window_text(const app::AudioPump& audio);

}
