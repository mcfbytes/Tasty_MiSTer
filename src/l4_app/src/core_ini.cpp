// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_ini.h"

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "core_ini_mounts.h"
#include "os/small_file.h"

#include "app/board_ops.h"
#include "app/config_apply.h"
#include "app/settings_view.h"
#include "cores/registry.h"
#include "hal/boot_handoff.h"
#include "infra/byte_view.h"
#include "os/deadline.h"
#include "svc/config/ini_findings.h"
#include "svc/config/setting_traits.h"
#include "svc/ini_catalog.h"
#include "svc/scan_filter.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr char kSizeSeparator = 'x';
constexpr char kRefreshSeparator = '@';
constexpr char kDecimalPoint = '.';

}

std::string video_mode_name(const svc::IniScope::VideoMode& mode, bool with_refresh) {
    std::string name = std::to_string(mode.resolution().width);
    name += kSizeSeparator;
    name += std::to_string(mode.resolution().height);
    if (!with_refresh)
        return name;

    const svc::IniScope::RefreshTenths hz = mode.refresh().value_or(svc::IniScope::RefreshTenths{});
    name += kRefreshSeparator;
    name += std::to_string(hz.whole_hertz());
    name += kDecimalPoint;
    name += std::to_string(hz.tenth());
    return name;
}

namespace detail {

bool mount_present(std::string_view needle, std::string_view path) {
    if (needle.empty())
        return true;
    std::array<char, kProcMountsTextMax> text{};
    const std::string target{path};
    const auto n = os::read_small_file(target.c_str(), std::span<char>(text));
    if (!n)
        return false;
    return std::string_view(n->data(), n->size()).find(needle) != std::string_view::npos;
}

}

void CoreIni::arm_replay(bool strict) noexcept {
    replay_ = true;
    strict_ = strict;
}

CoreIni::Resolved CoreIni::resolve(
    std::string_view conf_name,
    const MraFacts& facts,
    infra::OptRef<hal::IBootHandoff> page
) {
    TASTY_SEAT_BODY(CoreIni);
    Resolved out;

    svc::IniCatalog cat;
    if (auto entries = vfs_.scan(
            "",
            svc::ScanFilter{.extensions = "INI", .directories = false, .files = true}
        )) {
        cat.index = svc::AltIniIndex::from_scan(*entries);
    }
    if (auto entries = vfs_.scan(
            svc::kIniFolder,
            svc::ScanFilter{.extensions = "INI", .directories = false}
        )) {
        cat.index.add_folder(*entries);
    }
    std::uint8_t alt = 0;
    if (page) {
        if (const auto cells = page->handoff())
            alt = cells->altcfg.value_or(0);
    }
    cat.active = svc::ini_choice_of_handoff(alt);
    ini_cell_.publish(cat);
    core_name_ = effective_name(conf_name, facts);
    orig_core_name_ = conf_name;
    core_sections_ = load_kind_sections(facts);

    video_qualified_.clear();
    video_unqualified_.clear();

    std::string text;
    unreadable_ = false;
    if (auto bytes = read_ini_whole(vfs_, cat.active_name())) {
        text.assign(infra::as_text(std::span(*bytes)));
    } else {
        unreadable_ = !cat.active_name().empty() && bytes.error().code != Errc::not_found;
    }
    doc_ = svc::IniDocument::of(text);
    out.cfg = parsed_();
    const svc::ConfigSnapshot& cfg = out.cfg;
    if (!boot_pending_)
        return out;

    if (!cfg.waitmount().empty() && !cores::profile_for(conf_name).host.front_end) {
        if (!wait_for_mount_(cfg.waitmount()))
            out.waitmount_exhausted = true;
    }

    load_known_dacs(vfs_);
    boot_handoff_.clear();
    if (const launcher::LauncherProfile* l = launcher::launcher_for_main(cfg.main_binary())) {
        out.launcher = infra::OptRef<const launcher::LauncherProfile>{*l};
        return out;
    }
    if (auto exe = alternate_executable(vfs_, cfg.main_binary(), self_exe_path())) {
        boot_handoff_ = std::move(*exe);
    }
    return out;
}

svc::config_parser::PassNames CoreIni::pass_names() const noexcept {
    return svc::config_parser::PassNames{
        .video_qualified = video_qualified_,
        .video_unqualified = video_unqualified_,
        .core_name = core_name_,
        .orig_core_name = orig_core_name_,
        .core_sections = core_sections_
    };
}

void CoreIni::read_problems_() {
    const svc::config_parser::PassNames names = pass_names();
    svc::ConfigBuilder logged{};
    problems_.log = svc::config_parser::parse_two_pass(doc_.text(), names, logged);

    svc::ConfigBuilder first{};
    svc::ParseLog unused{};
    saw_video_ = svc::config_parser::parse(doc_.text(), names, first, unused).saw_video_section;
    problems_.findings = svc::ini_findings(doc_);
    problems_.stamp = doc_.stamp();
    problems_.unreadable = unreadable_;
}

svc::ConfigSnapshot CoreIni::parsed_() {
    read_problems_();
    svc::ConfigSnapshot cfg = parse_ini_text(doc_.text(), pass_names(), svc::ConfigSnapshot{});
    if (replay_) {

        const svc::DirectVideo dv = svc::direct_video_resolved(cfg);
        cells_.direct_video.publish(svc::wire_of(dv));
        svc::ConfigBuilder replayed{cfg};
        replayed.values().waitmount[0] = '\0';
        if (!strict_ && dv != svc::DirectVideo::Off)
            replayed.values().direct_video = 0;
        cfg = replayed.finish();
    }
    return cfg;
}

void CoreIni::adopt(const svc::ConfigSnapshot& cfg) {
    TASTY_SEAT_BODY(CoreIni);
    saved_ = cfg;
    publish_saved_();
}

void CoreIni::publish_saved_() {
    cell_.publish(saved_);
    cells_.idle.publish(idle_knobs_of(saved_));
    cells_.autosave.publish(autosave_knobs_of(saved_));
    if (input_rules_cell_) {
        input_rules_ = svc::input::parse_input_rules(saved_);
        input_rules_cell_->publish(input_rules_);
    }
    cells_.settings_view.publish(settings_view_of(doc_, pass_names(), saved_));
    compose_in_force_();
    publish_beside_();
    boot_pending_ = false;
}

void CoreIni::republish(const svc::IniDocument& doc) {
    TASTY_SEAT_BODY(CoreIni);
    doc_ = doc;
    unreadable_ = false;

    if (boot_pending_)
        return;
    saved_ = parsed_();
    publish_saved_();
}

void CoreIni::compose_in_force_() {
    in_force_.overlay = overlay_.kind();
    if (overlay_.active()) {
        in_force_.cfg = parse_ini_text(overlay_.text(), pass_names(), saved_);
    } else {
        in_force_.cfg = saved_;
    }
    auto_direct_video_ = in_force_.cfg.direct_video() == svc::DirectVideo::Auto;
    if (auto_direct_video_ && dac_match_)
        in_force_.cfg = dac_laid_(in_force_.cfg);
    in_force_conf_ = conf_switches(in_force_.cfg);
}

void CoreIni::publish_beside_() {
    video_ini_cell_.publish(in_force_);
    ini_problems_cell_.publish(problems_);
}

void CoreIni::republish_in_force() {
    TASTY_SEAT_BODY(CoreIni);
    compose_in_force_();

    if (boot_pending_)
        return;
    publish_beside_();
}

CoreIni::TrialEffect CoreIni::trial_effect(const svc::IniEdit& edit) {
    TASTY_SEAT_BODY(CoreIni);
    TrialOverlay trial;
    if (!trial.begin_trial(edit, os::Deadline::immediate()))
        return TrialEffect::WouldNotLay;
    probe_ = parse_ini_text(trial.text(), pass_names(), saved_);

    if (dac_match_ && probe_.direct_video() == svc::DirectVideo::Auto)
        probe_ = dac_laid_(probe_);
    for (const svc::SettingTraits& t : svc::kSettingTraits) {
        if (!svc::reads_alike(t.id, probe_, in_force_.cfg))
            return TrialEffect::Changes;
    }
    return TrialEffect::NoChange;
}

bool CoreIni::take_core_mode(const svc::IniScope::VideoMode& mode) {
    TASTY_SEAT_BODY(CoreIni);
    video_qualified_ = video_mode_name(mode, true);
    video_unqualified_ = video_mode_name(mode, false);

    if (boot_pending_ || !saw_video_)
        return false;
    saved_ = parsed_();
    publish_saved_();
    return true;
}

bool CoreIni::wait_for_mount_(std::string_view needle) {
    constexpr unsigned kPollMs = 1000;
    constexpr unsigned kBudgetMs = 60'000;
    for (unsigned waited = 0;; waited += kPollMs) {
        if (detail::mount_present(needle))
            return true;
        if (waited >= kBudgetMs)
            return false;
        sleep_ms(sleeper_, std::chrono::milliseconds{kPollMs});
    }
}

}
