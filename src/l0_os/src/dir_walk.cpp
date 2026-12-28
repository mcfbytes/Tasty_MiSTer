// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/dir_walk.h"

#include <cerrno>

namespace mister::os {

namespace {

[[nodiscard]] DirWalk::Kind kind_of(unsigned char type) noexcept {
    switch (type) {
        case DT_UNKNOWN:
            return DirWalk::Kind::Unknown;
        case DT_REG:
            return DirWalk::Kind::Regular;
        case DT_DIR:
            return DirWalk::Kind::Directory;
        case DT_LNK:
            return DirWalk::Kind::Link;
    }
    return DirWalk::Kind::Other;
}

}

Ex<DirWalk> DirWalk::open(const char* path) noexcept {
    ::DIR* const dir = ::opendir(path);
    if (dir == nullptr)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return DirWalk{dir};
}

Ex<std::optional<DirWalk::Entry>> DirWalk::next() noexcept {

    errno = 0;
    const ::dirent* const entry = ::readdir(dir_.get());
    if (entry != nullptr)
        return std::optional<Entry>{Entry{.name = entry->d_name, .kind = kind_of(entry->d_type)}};
    if (errno != 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return std::optional<Entry>{};
}

}
