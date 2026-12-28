// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/boot_handoff.h"

#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "app/config_apply.h"
#include "infra/prelude.h"
#include "os/detached_exec.h"

namespace mister::app {

void BootHandoff::sync_() noexcept {
    ::sync();
}

void BootHandoff::pause_() noexcept {
    sleep_ms(sleeper_, kSettlePause);
}

ExitReboot BootHandoff::exec_alternate_(const char* exe, const BootArgs& args) {

    std::fprintf(
        stderr,
        "mister: current exec is %s, core requires exec %s: handing off\n",
        self_exe_path().c_str(),
        exe
    );

    std::vector<const char*> argv{exe, args.core};
    if (const char* const companion = args.companion.value_or(nullptr))
        argv.push_back(companion);
    (void)os::detach_and_exec(exe, argv);

    return ExitReboot::Cold;
}

Ex<void> BootHandoff::re_exec_(const LoadRequest& req) {
    const std::string app = self_exe_path();
    if (app.empty()) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    const std::string path(req.path.view());
    const std::string xml(req.xml.view());

    std::vector<const char*> argv{app.c_str(), path.c_str()};
    if (!xml.empty())
        argv.push_back(xml.c_str());

    return std::unexpected(os::detach_and_exec(app.c_str(), argv));
}

}
