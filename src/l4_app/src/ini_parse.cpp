// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ini_parse.h"

#include "app/config_apply.h"
#include "app/types.h"
#include "app/video_ini.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "svc/config_parser.h"
#include "svc/ini_catalog.h"
#include "svc/vfs.h"

#include <array>
#include <chrono>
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
    if (size > kIniCap)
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
    c.set(B::VgaScaler, cfg.vga_scaler())
        .set(B::VgaSog, cfg.vga_sog())
        .set(B::Csync, cfg.csync())
        .set(B::Ypbpr, vga_mode_of(cfg.vga_mode_ini()) == VgaMode::YPbPr)
        .set(B::ForcedScandoubler, cfg.forced_scandoubler())
        .set(B::Audio96k, cfg.hdmi_audio_96k())
        .set(B::Dvi, dvi_mode_of(cfg.dvi_mode_ini()) == DviModeIni::Dvi)
        .set(B::HdmiLimited1, (cfg.hdmi_limited_ini() & 1u) != 0)
        .set(B::HdmiLimited2, (cfg.hdmi_limited_ini() & 2u) != 0)
        .set(B::DirectVideo, svc::direct_video_resolved(cfg) != svc::DirectVideo::Off)
        .set(B::DirectVideo2, svc::direct_video_resolved(cfg) == svc::DirectVideo::Auto);
    return c;
}

[[nodiscard]] proto::ConfSwitches default_conf_switches() noexcept {
    return conf_switches(svc::ConfigSnapshot{});
}

IdleKnobs idle_knobs_of(const svc::ConfigSnapshot& cfg) noexcept {
    return IdleKnobs{
        .osd_timeout = cfg.osd_timeout(),
        .video_off = cfg.video_off(),
        .video_off_logo = cfg.video_off_logo(),
        .fb_terminal = cfg.fb_terminal()
    };
}

AutosaveKnobs autosave_knobs_of(const svc::ConfigSnapshot& cfg) noexcept {
    AutosaveKnobs k{.enabled = cfg.autosave()};
    if (cfg.autosave_info() != std::chrono::seconds::zero())
        k.saved_toast = cfg.autosave_info();
    return k;
}

}
