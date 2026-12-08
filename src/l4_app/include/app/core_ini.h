// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "app/board_ops.h"
#include "app/ini_cell.h"
#include "app/ini_parse.h"
#include "app/launcher/launcher_profile.h"
#include "app/mra_facts.h"
#include "app/settings_view.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/config/ini_document.h"
#include "svc/config/ini_stamp.h"
#include "svc/config_parser.h"

namespace mister::svc {
class Vfs;
}

namespace mister::hal {
class IBootHandoff;
}

namespace mister::app {

class CoreIni final {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Resolved {
        svc::ConfigSnapshot cfg{};
        bool waitmount_exhausted = false;
        infra::OptRef<const launcher::LauncherProfile> launcher{};
    };

    CoreIni(
        ConfigCell& cell,
        IniCell& ini_cell,
        const svc::Vfs& vfs,
        infra::OptRef<ISleeper> sleeper,
        infra::OptRef<hal::IBootHandoff> handoff
    ) noexcept
        : cell_(cell),
          ini_cell_(ini_cell),
          vfs_(vfs),
          sleeper_(sleeper),
          handoff_(handoff) {}

    CoreIni(const CoreIni&) = delete;
    CoreIni& operator=(const CoreIni&) = delete;

    void arm_replay(bool strict) noexcept;

    [[nodiscard]] Resolved resolve(std::string_view conf_name, const MraFacts& facts);

    void publish(const svc::ConfigSnapshot& cfg);

    [[nodiscard]] ConfigCell& cell() noexcept { return cell_; }

    [[nodiscard]] svc::IniCatalog catalog() const noexcept { return ini_cell_.sample().value; }

    [[nodiscard]] bool boot_parsed() const noexcept { return !boot_pending_; }

    [[nodiscard]] const std::string& boot_handoff() const noexcept { return boot_handoff_; }

    [[nodiscard]] const xthread::Telemetry<std::uint8_t, SeatTag::Main>&
    direct_video_cell() const noexcept {
        return dv_cell_;
    }

    [[nodiscard]] const IdleKnobsCell& idle_cell() const noexcept { return idle_cell_; }

    [[nodiscard]] const AutosaveKnobsCell& autosave_cell() const noexcept { return autosave_cell_; }

    [[nodiscard]] const SettingsViewCell& settings_view_cell() const noexcept {
        return settings_view_cell_;
    }

    [[nodiscard]] svc::IniStamp parsed_stamp() const noexcept { return doc_.stamp(); }

    [[nodiscard]] svc::config_parser::PassNames pass_names() const noexcept;

    void republish(const svc::IniDocument& doc);

private:
    [[nodiscard]] bool wait_for_mount_(std::string_view needle);

    [[nodiscard]] svc::ConfigSnapshot parsed_();

    ConfigCell& cell_;
    IniCell& ini_cell_;
    const svc::Vfs& vfs_;
    infra::OptRef<ISleeper> sleeper_;
    infra::OptRef<hal::IBootHandoff> handoff_;
    bool replay_ = false;
    bool strict_ = false;
    xthread::Telemetry<std::uint8_t, SeatTag::Main> dv_cell_{};
    IdleKnobsCell idle_cell_{};
    AutosaveKnobsCell autosave_cell_{};
    SettingsViewCell settings_view_cell_{};
    bool boot_pending_ = true;
    std::string boot_handoff_;

    svc::IniDocument doc_ = svc::IniDocument::of({});
    std::string core_name_;
    std::string orig_core_name_;
    std::span<const std::string_view> core_sections_{};
};

}
