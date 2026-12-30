// SPDX-License-Identifier: GPL-3.0-or-later
#include "boot_facts.h"

#include <cstddef>
#include <cstdio>
#include <string_view>

#include "boot_parts.h"
#include "os/host_probe.h"
#include "svc/vfs.h"

namespace mister::fw {

BootFacts read_boot_facts(const BootParts& plat) noexcept {
    static_assert(
        sizeof(TASTY_VDATE) == 7,
        "video-rule: TASTY_VDATE is YYMMDD — six chars plus the NUL, the "
        "exact width menu.cpp renders"
    );
    BootFacts out{};
    (void)out.version.assign(std::string_view{TASTY_VDATE});

    constexpr std::size_t kOsVersionBytes = 6;
    if (FILE* f = std::fopen("/MiSTer.version", "r")) {
        char raw[kOsVersionBytes + 1] = {};
        if (std::fread(raw, kOsVersionBytes, 1, f) == 1) {
            (void)out.os_version.assign(std::string_view{raw});
        }
        (void)std::fclose(f);
    }

    out.kernel = plat.kernel_rt;
    out.kernel_release = os::read_kernel_release();
    (void)out.board.assign(plat.board_model);
    out.storage_usb = plat.vfs.root().on_usb();
    out.storage_sd_fallback = plat.storage_sd_fallback;
    out.tools = app::probe_image_tools();
    return out;
}

}
