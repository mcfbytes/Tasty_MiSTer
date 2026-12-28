// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/stat.h>

#include <chrono>
#include <cstdint>
#include <string>

#include "os/file_create.h"
#include "os/file_time.h"
#include "svc/file_facts.h"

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

[[nodiscard]] inline proto::FileSize size_of(const struct ::stat& st) noexcept {
    return proto::FileSize{static_cast<std::uint64_t>(st.st_size)};
}

[[nodiscard]] inline FileFacts facts_of(const struct ::stat& st) noexcept {
    const FileFacts::Kind kind = S_ISREG(st.st_mode) ? FileFacts::Kind::File
        : S_ISDIR(st.st_mode)                        ? FileFacts::Kind::Dir
                                                     : FileFacts::Kind::Other;
    return FileFacts{
        .id = {.device = st.st_dev, .inode = st.st_ino},
        .kind = kind,
        .size = kind == FileFacts::Kind::File ? size_of(st) : proto::FileSize{},
        .modified = std::chrono::floor<std::chrono::seconds>(os::mtime_of(st)),
        .owner_may_write = (st.st_mode & S_IWUSR) != 0
    };
}

}
