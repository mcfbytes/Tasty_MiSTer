// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/volume_bar.h"

#include <cstddef>
#include <string>

#include "app/audio_pump.h"
#include "proto/types.h"
#include "ui/osd_renderer.h"

namespace mister::ui {

std::string volume_bar(VolumeCuts cuts) {
    constexpr std::size_t kCells = 8;
    const auto shortened = [](std::string bar, proto::Attenuation by) {
        for (; by.louder() != by && !bar.empty(); by = by.louder())
            bar.pop_back();
        return bar;
    };
    const std::string room = shortened(
        std::string(kCells, glyph_char(Glyph::BarFilled)),
        cuts.core
    );
    std::string bar = shortened(room, cuts.own);
    bar.resize(room.size(), glyph_char(Glyph::BarEmpty));
    return bar;
}

std::string master_volume_bar(const app::AudioPump& audio) {
    const auto& model = audio.model();
    const proto::Attenuation core = audio.filter_answered() ? proto::Attenuation{}
                                                            : model.lead_with_boost().attenuation();
    return volume_bar({.core = core, .own = model.attenuation()});
}

std::string volume_window_text(const app::AudioPump& audio) {
    std::string text{glyph_char(Glyph::Speaker)};
    text.push_back(' ');
    return text.append(audio.model().muted() ? "Mute" : master_volume_bar(audio));
}

}
