// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_ini.h"

#include <array>
#include <span>
#include <string_view>

#include "app/ini_parse.h"
#include "infra/byte_view.h"
#include "svc/config_snapshot.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr std::array<std::string_view, 2> kDacFiles{"dv_dac.txt", "dv_dac_user.txt"};

}

void CoreIni::load_known_dacs(const svc::Vfs& vfs) {
    TASTY_SEAT_BODY(CoreIni);
    dacs_ = svc::video::KnownDacTable{};
    for (const std::string_view name : kDacFiles) {

        if (auto bytes = read_ini_whole(vfs, name))
            dacs_.append_file(infra::as_text(std::span(*bytes)));
    }
    dacs_.use_builtin_if_empty();
}

bool CoreIni::take_display_id(const svc::video::DisplayId& id) {
    TASTY_SEAT_BODY(CoreIni);
    std::optional<svc::video::KnownDac> match{};
    if (id.maker)
        match = dacs_.match(*id.maker);
    if (match == dac_match_)
        return false;
    dac_match_ = match;

    if (boot_pending_ || !auto_direct_video_)
        return false;
    compose_in_force_();
    publish_beside_();
    return true;
}

svc::ConfigSnapshot CoreIni::dac_laid_(const svc::ConfigSnapshot& cfg) const {
    TASTY_SEAT_BODY(CoreIni);
    svc::ConfigBuilder laid{cfg};
    if (!dac_match_)
        return laid.finish();
    const svc::video::KnownDac& row = *dac_match_;
    laid.values().direct_video = svc::wire_of(svc::DirectVideo::On);
    laid.values().hdmi_limited = svc::video::wire_of(row.range);
    laid.values().hdmi_audio_96k = row.audio_96k;
    if (row.composite_sync)
        laid.values().csync = *row.composite_sync;
    return laid.finish();
}

}
