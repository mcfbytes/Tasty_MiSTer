// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/board_ops.h"
#include "app/ini_cell.h"
#include "app/ini_parse.h"
#include "app/ini_problems.h"
#include "app/launcher/launcher_profile.h"
#include "app/mra_facts.h"
#include "app/settings_view.h"
#include "app/stdout_router.h"
#include "app/trial_overlay.h"
#include "app/video_ini_cell.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/config/ini_document.h"
#include "svc/config/ini_edit.h"
#include "svc/config/ini_stamp.h"
#include "svc/config_parser.h"
#include "svc/config/ini_scope.h"
#include "svc/input/input_rules_cell.h"
#include "svc/video/known_dac.h"
#include "proto/conf_switches.h"

namespace mister::svc {
class Vfs;
}

namespace mister::hal {
class IBootHandoff;
}

namespace mister::app {

[[nodiscard]] std::string video_mode_name(const svc::IniScope::VideoMode& mode, bool with_refresh);

class CoreIni final {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Resolved {
        svc::ConfigSnapshot cfg{};
        bool waitmount_exhausted = false;
        infra::OptRef<const launcher::LauncherProfile> launcher{};
    };

    struct Outputs {
        VideoIniCell& video_ini;
        IniProblemsCell& problems;

        infra::OptRef<svc::input::InputRulesCell> input_rules{};
    };

    CoreIni(
        ConfigCell& cell,
        IniCell& ini_cell,
        Outputs out,
        const svc::Vfs& vfs,
        infra::OptRef<ISleeper> sleeper,
        infra::OptRef<hal::IBootHandoff> handoff
    ) noexcept
        : cell_(cell),
          ini_cell_(ini_cell),
          video_ini_cell_(out.video_ini),
          ini_problems_cell_(out.problems),
          input_rules_cell_(out.input_rules),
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

    [[nodiscard]] StdoutRouter::Sink saved_stdout_sink() const noexcept {
        return StdoutRouter::sink_for(saved_.values().debug);
    }

    [[nodiscard]] const SettingsViewCell& settings_view_cell() const noexcept {
        return settings_view_cell_;
    }

    [[nodiscard]] svc::IniStamp parsed_stamp() const noexcept { return doc_.stamp(); }

    [[nodiscard]] svc::config_parser::PassNames pass_names() const noexcept;

    void republish(const svc::IniDocument& doc);

    [[nodiscard]] TrialOverlay& overlay() noexcept { return overlay_; }

    [[nodiscard]] const TrialOverlay& overlay() const noexcept { return overlay_; }

    void republish_in_force();

    enum class TrialEffect : std::uint8_t { WouldNotLay, NoChange, Changes };
    [[nodiscard]] TrialEffect trial_effect(const svc::IniEdit& edit);

    [[nodiscard]] proto::ConfSwitches in_force_switches() const noexcept { return in_force_conf_; }

    [[nodiscard]] bool take_core_mode(const svc::IniScope::VideoMode& mode);

    [[nodiscard]] bool take_display_id(const svc::video::DisplayId& id);

    void load_known_dacs(const svc::Vfs& vfs);

    [[nodiscard]] const VideoIniCell& video_ini_cell() const noexcept { return video_ini_cell_; }

    [[nodiscard]] const IniProblemsCell& ini_problems_cell() const noexcept {
        return ini_problems_cell_;
    }

private:
    [[nodiscard]] bool wait_for_mount_(std::string_view needle);

    [[nodiscard]] svc::ConfigSnapshot parsed_();

    void read_problems_();

    void compose_in_force_();

    [[nodiscard]] svc::ConfigSnapshot dac_laid_(const svc::ConfigSnapshot& cfg) const;

    void publish_beside_();

    ConfigCell& cell_;
    IniCell& ini_cell_;
    VideoIniCell& video_ini_cell_;
    IniProblemsCell& ini_problems_cell_;
    infra::OptRef<svc::input::InputRulesCell> input_rules_cell_;
    const svc::Vfs& vfs_;
    infra::OptRef<ISleeper> sleeper_;
    infra::OptRef<hal::IBootHandoff> handoff_;
    bool replay_ = false;
    bool strict_ = false;
    xthread::Telemetry<std::uint8_t, SeatTag::Main> dv_cell_{};
    IdleKnobsCell idle_cell_{};
    AutosaveKnobsCell autosave_cell_{};
    SettingsViewCell settings_view_cell_{};
    TrialOverlay overlay_{};
    proto::ConfSwitches in_force_conf_{};

    svc::ConfigSnapshot saved_{};
    VideoIniSnapshot in_force_{};
    svc::ConfigSnapshot probe_{};
    svc::input::InputRules input_rules_{};

    svc::video::KnownDacTable dacs_{};
    std::optional<svc::video::KnownDac> dac_match_{};
    bool auto_direct_video_ = false;
    IniProblems problems_{};
    bool saw_video_ = false;
    bool unreadable_ = false;

    std::string video_qualified_;
    std::string video_unqualified_;
    bool boot_pending_ = true;
    std::string boot_handoff_;

    svc::IniDocument doc_ = svc::IniDocument::of({});
    std::string core_name_;
    std::string orig_core_name_;
    std::span<const std::string_view> core_sections_{};
};

}
