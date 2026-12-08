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
#include "svc/ini_catalog.h"
#include "svc/scan_filter.h"
#include "svc/vfs.h"

namespace mister::app {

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

CoreIni::Resolved CoreIni::resolve(std::string_view conf_name, const MraFacts& facts) {
    TASTY_SEAT_BODY(CoreIni);
    Resolved out;

    svc::IniCatalog cat;
    if (auto entries = vfs_.scan(
            "",
            svc::ScanFilter{.extensions = "INI", .directories = false, .files = true}
        )) {
        cat.index = svc::AltIniIndex::from_scan(*entries);
    }
    std::uint8_t alt = 0;
    if (handoff_) {
        if (const auto page = handoff_->handoff())
            alt = page->altcfg.value_or(0);
    }
    cat.active = svc::ini_choice_of_handoff(alt);
    ini_cell_.publish(cat);
    core_name_ = effective_name(conf_name, facts);
    orig_core_name_ = conf_name;
    core_sections_ = load_kind_sections(facts);

    std::string text;
    if (auto bytes = read_ini_whole(vfs_, cat.active_name()))
        text.assign(infra::as_text(std::span(*bytes)));
    doc_ = svc::IniDocument::of(text);
    out.cfg = parsed_();
    const svc::ConfigSnapshot& cfg = out.cfg;
    if (!boot_pending_)
        return out;

    if (cfg.values().waitmount[0] != '\0' && !cores::profile_for(conf_name).host.front_end) {
        if (!wait_for_mount_(cfg.values().waitmount))
            out.waitmount_exhausted = true;
    }
    boot_handoff_.clear();
    if (const launcher::LauncherProfile* l = launcher::launcher_for_main(cfg.values().main)) {
        out.launcher = infra::OptRef<const launcher::LauncherProfile>{*l};
        return out;
    }
    if (auto exe = alternate_executable(vfs_, cfg.values().main, self_exe_path())) {
        boot_handoff_ = std::move(*exe);
    }
    return out;
}

svc::config_parser::PassNames CoreIni::pass_names() const noexcept {
    return svc::config_parser::PassNames{
        .core_name = core_name_,
        .orig_core_name = orig_core_name_,
        .core_sections = core_sections_
    };
}

svc::ConfigSnapshot CoreIni::parsed_() {
    svc::ConfigSnapshot cfg = parse_ini_text(doc_.text(), pass_names(), svc::ConfigSnapshot{});
    if (replay_) {

        const svc::DirectVideo dv = svc::direct_video_resolved(cfg);
        dv_cell_.publish(svc::wire_of(dv));
        svc::ConfigBuilder replayed{cfg};
        replayed.values().waitmount[0] = '\0';
        if (!strict_ && dv != svc::DirectVideo::Off)
            replayed.values().direct_video = 0;
        cfg = replayed.finish();
    }
    return cfg;
}

void CoreIni::publish(const svc::ConfigSnapshot& cfg) {
    TASTY_SEAT_BODY(CoreIni);
    cell_.publish(cfg);
    idle_cell_.publish(idle_knobs_of(cfg));
    autosave_cell_.publish(autosave_knobs_of(cfg));
    settings_view_cell_.publish(settings_view_of(doc_, pass_names(), cfg));
    boot_pending_ = false;
}

void CoreIni::republish(const svc::IniDocument& doc) {
    TASTY_SEAT_BODY(CoreIni);
    doc_ = doc;

    if (boot_pending_)
        return;
    publish(parsed_());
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
