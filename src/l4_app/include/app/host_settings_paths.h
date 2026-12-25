// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/seat.h"

namespace mister::app {

struct HostSettingsPaths {
    TASTY_SEAT_EXEMPT(component);

    std::string_view linux_dir = "/media/fat/linux";
    std::string_view security_conf = "/media/fat/linux/security.conf";

    std::string_view security_sh = "/usr/lib/mister/security.sh";

    std::string_view samba_conf = "/etc/samba/smb.conf";
    std::string_view zoneinfo = "/usr/share/zoneinfo/posix";
    std::string_view zone_file = "/media/fat/linux/timezone";
    std::string_view storage_file = "/media/fat/config/device.bin";

    std::string_view media_dir = "/media";
};

}
