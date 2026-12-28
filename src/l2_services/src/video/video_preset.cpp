// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/video_preset.h"

#include <optional>
#include <string_view>

#include "infra/ascii.h"
#include "svc/text_lines.h"

namespace mister::svc::video {

namespace {
constexpr std::string_view kMaskKey = "mask=";
constexpr std::string_view kMaskModeKey = "maskmode=";
constexpr std::string_view kGammaKey = "gamma=";

[[nodiscard]] std::string_view preset_arg(std::string_view value) {

    std::string_view s = value.substr(0, kScalerNameCap);
    s = s.substr(0, s.find_first_of("\r\n"));
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
        s.remove_suffix(1);
    return s;
}

[[nodiscard]] bool is_off_word(std::string_view arg) {
    return infra::ieq(arg, "off") || infra::ieq(arg, "none");
}

void apply_slot(ScalerSlot& slot, std::string_view arg) {
    if (arg.empty())
        return;
    if (infra::ieq(arg, "same") || infra::ieq(arg, "off")) {
        slot.mode = ScalerSlotMode::off();
        return;
    }
    (void)slot.name.assign(arg);
    slot.mode = ScalerSlotMode::from_file();
}

struct ModeWord {
    std::string_view word;
    ShadowMaskMode mode;
};

constexpr ModeWord kMaskModeWords[] = {
    {"1x", ShadowMaskMode::X1},
    {"2x", ShadowMaskMode::X2},
    {"1x rotated", ShadowMaskMode::X1Rotated},
    {"2x rotated", ShadowMaskMode::X2Rotated},
};

struct SlotKey {
    std::string_view key;
    VFilter slot;
};

constexpr SlotKey kSlotKeys[] = {
    {"hfilter=", VFilter::Horz},
    {"vfilter=", VFilter::Vert},
    {"sfilter=", VFilter::Scanlines},
    {"ifilter=", VFilter::Ilace},
};
}

PresetResult apply_video_preset(std::string_view text, const VideoFilterModel& base) {
    PresetResult out{base, {}};
    TextLines cursor{text};
    while (const std::optional<std::string_view> line = cursor.next()) {
        bool slot_key = false;
        for (const SlotKey& k : kSlotKeys) {
            if (!infra::istarts_with(*line, k.key))
                continue;
            apply_slot(
                out.model.scaler[ScalerSlotIndex::of(k.slot)],
                preset_arg(line->substr(k.key.size()))
            );
            out.touched.scaler = true;
            slot_key = true;
            break;
        }
        if (slot_key)
            continue;
        if (infra::istarts_with(*line, kMaskKey)) {
            out.touched.mask = true;
            const std::string_view arg = preset_arg(line->substr(kMaskKey.size()));
            if (arg.empty())
                continue;
            if (is_off_word(arg))
                out.model.mask.mode = ShadowMaskMode::None;
            else
                (void)out.model.mask.file.assign(arg);
        } else if (infra::istarts_with(*line, kMaskModeKey)) {
            out.touched.mask = true;
            const std::string_view arg = preset_arg(line->substr(kMaskModeKey.size()));
            if (is_off_word(arg)) {
                out.model.mask.mode = ShadowMaskMode::None;
                continue;
            }
            for (const ModeWord& m : kMaskModeWords) {
                if (infra::ieq(arg, m.word))
                    out.model.mask.mode = m.mode;
            }
        } else if (infra::istarts_with(*line, kGammaKey)) {
            out.touched.gamma = true;
            const std::string_view arg = preset_arg(line->substr(kGammaKey.size()));
            if (arg.empty())
                continue;
            if (is_off_word(arg)) {
                out.model.gamma.enabled = false;
            } else {
                (void)out.model.gamma.curve.assign(arg);
                out.model.gamma.enabled = true;
            }
        }
    }
    return out;
}

}
