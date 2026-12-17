// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/sound_pane.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/audio_pump.h"
#include "infra/opt_ref.h"
#include "proto/types.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_value.h"
#include "svc/types.h"
#include "ui/confirm_launch.h"
#include "ui/page_context.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/settings_port.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"

#include "status_words.h"

namespace mister::ui {

namespace {

constexpr svc::SettingNumber kAudio96k{1};
constexpr svc::SettingNumber kAudio48k{0};

std::string level_text(proto::Attenuation attenuation) {
    constexpr int kPositions = proto::Attenuation::kMax + 1;
    for (std::uint8_t step = 0; step <= proto::Attenuation::kMax; ++step) {
        if (attenuation == proto::Attenuation::of(step))
            return digits(kPositions - step) + std::string{kOf} + digits(kPositions);
    }
    return {};
}

}

SoundPane::SoundPane(const HdPlanInputs& in)
    : StatusPaneOf(in, Brief{.title = "Sound"}, layout_()) {
    TASTY_SEAT_BODY(SoundPane);
}

auto SoundPane::layout_() -> Layout {
    Layout out;
    for (const SndItem item :
         {SndItem::Rate, SndItem::Volume, SndItem::Core, SndItem::Mute, SndItem::Filter})
        out.add(item);
    return out;
}

bool SoundPane::do_shown(const StatusPaneParts&, SndItem, PaneUnit) const {
    return true;
}

auto SoundPane::do_line(const StatusPaneParts& parts, SndItem item, PaneUnit) const -> Line {
    const std::string unavailable = parts.unanswered(false);
    if (item == SndItem::Rate) {
        const SettingAccess access{
            parts.ctx().settings,
            parts.ctx().clock,
            infra::OptRef<ConfirmLaunch>{}
        };
        std::string value = unavailable;
        if (access.port()) {
            const std::optional<svc::SettingNumber>
                rate = access.current(svc::SettingId::HdmiAudio96k).as_number();
            if (rate == kAudio96k)
                value = "96 kHz";
            if (rate == kAudio48k)
                value = "48 kHz";
        }
        return Line{.label = "Output rate", .value = std::move(value)};
    }
    if (!parts.ctx().audio) {
        const std::string_view label = item == SndItem::Volume ? "Volume"
            : item == SndItem::Core                            ? "Core volume"
            : item == SndItem::Mute                            ? "Mute"
                                                               : "Audio filter";
        return Line{.label = std::string{label}, .value = unavailable};
    }
    auto& model = parts.ctx().audio->model();
    switch (item) {
        case SndItem::Volume:
            return Line{
                .label = "Volume",
                .value = level_text(proto::Attenuation::of(model.volume_byte()))
            };
        case SndItem::Core:
            return Line{
                .label = "Core volume",
                .value = level_text(proto::Attenuation::of(model.core_volume_byte()))
            };
        case SndItem::Mute:
            return Line{.label = "Mute", .value = std::string{model.muted() ? kOn : kOff}};
        case SndItem::Filter: {
            std::string value = unavailable;
            if (parts.ctx().audio->filter_answered())
                value = model.filter_enable() == svc::AfilterEnable::On ? "Custom" : "Internal";
            return Line{.label = "Audio filter", .value = std::move(value)};
        }
        case SndItem::Rate:
            break;
    }
    return Line{};
}

}
