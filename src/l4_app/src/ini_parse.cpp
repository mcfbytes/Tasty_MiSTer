// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ini_parse.h"

#include "app/config_apply.h"
#include "app/types.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "svc/config_parser.h"
#include "svc/ini_catalog.h"
#include "svc/vfs.h"

#include <array>
#include <span>
#include <string>

namespace mister::app {
namespace {

constexpr std::string_view kLoadKindSections[] = {"arcade", "arcade_vertical"};

}

std::span<const std::string_view> load_kind_sections(const MraFacts& facts) noexcept {
    if (facts.is_arcade && facts.vertical)
        return std::span{kLoadKindSections};
    if (facts.is_arcade)
        return std::span{kLoadKindSections}.first(1);
    if (facts.vertical)
        return std::span{kLoadKindSections}.last(1);
    return {};
}

svc::ConfigSnapshot parse_ini_text(
    std::string_view text,
    const svc::config_parser::PassNames& names,
    const svc::ConfigSnapshot& from
) {
    svc::ConfigBuilder edit{from};
    if (!text.empty())
        (void)svc::config_parser::parse_two_pass(text, names, edit);
    apply_vga_mode_fixup(edit);
    return edit.finish();
}

[[nodiscard]] Ex<std::vector<std::byte>> read_ini_whole(svc::IFile& file) {
    auto sz = file.size();
    if (!sz)
        return std::unexpected(sz.error());
    const proto::FileSize size = *sz;
    if (size > proto::FileSize{kIniCap})
        return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
    std::vector<std::byte> out;
    std::array<std::byte, 4096> chunk{};

    proto::FileOffset got = proto::kFileStart;
    while (size.holds(got)) {
        auto n = file.read_at(got, chunk);
        if (!n)
            return std::unexpected(n.error());
        if (n->empty())
            return std::unexpected(Error{Errc::short_read, ERR_SITE(), 0});
        const proto::FileSize answered = proto::FileSize::of(*n);
        if (got + answered > proto::kFileStart + size)
            return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
        const std::span<const std::byte> filled = n->first_in(std::span<const std::byte>(chunk));
        out.insert(out.end(), filled.begin(), filled.end());
        got += answered;
    }
    if (got != proto::kFileStart + size)
        return std::unexpected(Error{Errc::short_read, ERR_SITE(), 0});
    return out;
}

[[nodiscard]] Ex<std::vector<std::byte>> read_ini_whole(
    const svc::Vfs& vfs,
    std::string_view name
) {
    auto f = vfs.open(name, svc::OpenMode::ReadWhole);
    if (!f)
        return std::unexpected(f.error());
    return read_ini_whole(**f);
}

[[nodiscard]] svc::ConfigSnapshot parse_ini_for_core(
    const svc::Vfs* vfs,
    const svc::ConfigSnapshot& defaults,
    std::string_view conf_str_name,
    const MraFacts& facts,
    const svc::IniCatalog& ini
) {
    std::string text;
    if (vfs != nullptr) {
        if (auto bytes = read_ini_whole(*vfs, ini.active_name())) {
            text.assign(infra::as_text(std::span(*bytes)));
        }
    }
    const svc::config_parser::PassNames names{
        .core_name = effective_name(conf_str_name, facts),
        .orig_core_name = conf_str_name,
        .core_sections = load_kind_sections(facts)
    };
    return parse_ini_text(text, names, defaults);
}

[[nodiscard]] proto::ConfSwitches conf_switches(const svc::ConfigSnapshot& cfg) noexcept {
    using B = proto::ConfSwitches::Bit;
    proto::ConfSwitches c;
    c.set(B::VgaScaler, cfg.values().vga_scaler != 0)
        .set(B::VgaSog, cfg.values().vga_sog != 0)
        .set(B::Csync, cfg.values().csync != 0)
        .set(B::Ypbpr, vga_mode_of(cfg.values().vga_mode_int) == VgaMode::YPbPr)
        .set(B::ForcedScandoubler, cfg.values().forced_scandoubler != 0)
        .set(B::Audio96k, cfg.values().hdmi_audio_96k != 0)
        .set(B::Dvi, cfg.values().dvi_mode == 1)
        .set(B::HdmiLimited1, (cfg.values().hdmi_limited & 1u) != 0)
        .set(B::HdmiLimited2, (cfg.values().hdmi_limited & 2u) != 0)
        .set(B::DirectVideo, svc::direct_video_resolved(cfg) != svc::DirectVideo::Off)
        .set(B::DirectVideo2, svc::direct_video_resolved(cfg) == svc::DirectVideo::Auto);
    return c;
}

[[nodiscard]] proto::ConfSwitches default_conf_switches() noexcept {
    return conf_switches(svc::ConfigSnapshot{});
}

IdleKnobs idle_knobs_of(const svc::ConfigSnapshot& cfg) noexcept {
    return IdleKnobs{
        .osd_timeout = std::chrono::seconds{cfg.values().osd_timeout},
        .video_off = std::chrono::seconds{cfg.values().video_off},
        .video_off_logo = cfg.values().video_off_logo != 0,
        .fb_terminal = cfg.values().fb_terminal != 0
    };
}

AutosaveKnobs autosave_knobs_of(const svc::ConfigSnapshot& cfg) noexcept {
    AutosaveKnobs k{.enabled = cfg.values().autosave != 0};
    if (cfg.values().autosave_info != 0)
        k.saved_toast = std::chrono::seconds{cfg.values().autosave_info};
    return k;
}

}
