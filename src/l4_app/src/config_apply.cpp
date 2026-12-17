// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/config_apply.h"

#include "app/types.h"
#include "infra/ascii.h"
#include "os/file_create.h"

#include "svc/config_snapshot.h"
#include "svc/config_parser.h"
#include "svc/vfs.h"

#include <sys/stat.h>
#include <unistd.h>

#include <climits>
#include <cstdlib>
#include <span>
#include <utility>

namespace mister::app {

void apply_vga_mode_fixup(svc::ConfigBuilder& cfg) noexcept {
    svc::ConfigValues& values = cfg.values();
    const std::string_view v(values.vga_mode);
    if (v.empty())
        return;
    if (infra::ieq(v, "rgb"))
        values.vga_mode_int = wire_of(VgaMode::Rgb);
    if (infra::ieq(v, "ypbpr"))
        values.vga_mode_int = wire_of(VgaMode::YPbPr);
    if (infra::ieq(v, "svideo"))
        values.vga_mode_int = wire_of(VgaMode::SVideo);
    if (infra::ieq(v, "cvbs"))
        values.vga_mode_int = wire_of(VgaMode::Cvbs);
    if (infra::ieq(v, "subcarrier")) {
        values.vga_mode_int = wire_of(VgaMode::Subcarrier);
        values.csync = 1;
        values.forced_scandoubler = 0;
    }
}

std::string self_exe_path() {
    char buf[PATH_MAX] = {};
    const auto target = os::read_link("/proc/self/exe", std::span<char>(buf, sizeof(buf) - 1));
    if (!target || target->empty())
        return {};
    return std::string(target->data(), target->size());
}

std::optional<std::string> alternate_executable(
    const svc::Vfs& vfs,
    std::string_view cfg_main,
    std::string_view self_exe
) {
    if (cfg_main.empty() || self_exe.empty())
        return std::nullopt;

    const svc::SearchPolicy policy{svc::search::kRootOnly, true};
    auto resolved = vfs.resolve(cfg_main, policy);
    if (!resolved)
        return std::nullopt;

    if (os::path_kind(resolved->c_str()) != os::PathKind::Regular)
        return std::nullopt;

    if (infra::ieq(*resolved, self_exe))
        return std::nullopt;

    char real[PATH_MAX] = {};
    if (::realpath(resolved->c_str(), real) != nullptr
        && infra::ieq(std::string_view(real), self_exe)) {
        return std::nullopt;
    }
    return std::optional<std::string>(std::move(*resolved));
}

}
