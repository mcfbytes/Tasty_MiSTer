// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hotkey_verbs.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <linux/input-event-codes.h>

#include "app/cmd_verb.h"
#include "app/cmd_verb_sink.h"
#include "app/input/raw_key_edge.h"
#include "proto/types.h"
#include "ui/page_context.h"

namespace mister::ui {

namespace {

enum class HotkeyAct : std::uint8_t { ShotScaled, ShotNative, Quieter, Louder, ToggleMute };

struct HotkeyRow {
    svc::EvdevCode code;
    HotkeyAct act;
};

constexpr std::array<HotkeyRow, 5> kHotkeys{{
    {svc::EvdevCode{KEY_SYSRQ}, HotkeyAct::ShotScaled},
    {svc::EvdevCode{KEY_PRINT}, HotkeyAct::ShotNative},
    {svc::EvdevCode{KEY_VOLUMEDOWN}, HotkeyAct::Quieter},
    {svc::EvdevCode{KEY_VOLUMEUP}, HotkeyAct::Louder},
    {svc::EvdevCode{KEY_MUTE}, HotkeyAct::ToggleMute},
}};

[[nodiscard]] bool send(HotkeyAct act, app::ICmdVerbSink& route) noexcept {
    switch (act) {
        case HotkeyAct::ShotScaled:
            return route.on(app::CmdVerb::Screenshot{.path = {}, .scaled = true});
        case HotkeyAct::ShotNative:
            return route.on(app::CmdVerb::Screenshot{.path = {}, .scaled = false});
        case HotkeyAct::Quieter:
            return route.on(app::CmdVerb::VolumeNudge{.step = proto::VolumeStep::Quieter});
        case HotkeyAct::Louder:
            return route.on(app::CmdVerb::VolumeNudge{.step = proto::VolumeStep::Louder});
        case HotkeyAct::ToggleMute:
            return route.on(app::CmdVerb::VolumeToggle{});
    }
    return false;
}

}

bool HotkeyVerbs::claims(svc::EvdevCode code) noexcept {
    return std::ranges::contains(kHotkeys, code, &HotkeyRow::code);
}

bool HotkeyVerbs::take(const UiEvent& ev, PageContext& ctx) {
    TASTY_SEAT_BODY(HotkeyVerbs);
    const svc::EvdevCode code = svc::EvdevCode::of(ev.raw);
    const auto row = std::ranges::find(kHotkeys, code, &HotkeyRow::code);
    if (row == kHotkeys.end())
        return false;

    if (ev.raw.is_release() || ev.held_on())
        return true;
    if (!ctx.route || !send(row->act, *ctx.route))
        refusals_.add();
    return true;
}

}
