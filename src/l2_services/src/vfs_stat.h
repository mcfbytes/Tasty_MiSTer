// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "os/file_create.h"

namespace mister::svc::detail {

inline bool path_exists(const std::string& p) {
    return os::path_kind(p.c_str()) != os::PathKind::Absent;
}

inline bool path_is_dir(const std::string& p) {
    return os::path_kind(p.c_str()) == os::PathKind::Directory;
}

inline bool path_is_regular(const std::string& p) {
    return os::path_kind(p.c_str()) == os::PathKind::Regular;
}

}
