// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/linux_system_reset.h"

#include <sys/reboot.h>
#include <unistd.h>

#include <cerrno>

#include "infra/prelude.h"

namespace mister::os {

Ex<void> LinuxSystemReset::restart() {
    ::sync();
    if (::reboot(RB_AUTOBOOT) != 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

}
