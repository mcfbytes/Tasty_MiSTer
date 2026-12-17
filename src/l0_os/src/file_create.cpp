// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/file_create.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>

namespace mister::os {

std::expected<infra::UniqueFd, infra::Errno> open_existing(
    const char* path,
    OpenFlags flags
) noexcept {
    const int fd = ::open(path, flags.open_word());
    if (fd < 0)
        return std::unexpected(infra::Errno{errno});
    return infra::UniqueFd{fd};
}

std::expected<infra::UniqueFd, infra::Errno> open_created(
    const char* path,
    OpenFlags flags,
    infra::FileMode mode
) noexcept {
    const int fd = ::open(path, flags.open_word(), mode.create_mode());
    if (fd < 0)
        return std::unexpected(infra::Errno{errno});
    return infra::UniqueFd{fd};
}

std::expected<DirMade, infra::Errno> make_dir(const char* path, infra::FileMode mode) noexcept {
    if (::mkdir(path, mode.create_mode()) == 0)
        return DirMade::Created;
    if (errno == EEXIST)
        return DirMade::Existed;
    return std::unexpected(infra::Errno{errno});
}

std::expected<void, infra::Errno> make_fifo(const char* path, infra::FileMode mode) noexcept {
    if (::mkfifo(path, mode.create_mode()) != 0)
        return std::unexpected(infra::Errno{errno});
    return {};
}

std::expected<Removed, infra::Errno> remove_file(const char* path) noexcept {
    if (::unlink(path) == 0)
        return Removed::Gone;
    if (errno == ENOENT)
        return Removed::Absent;
    return std::unexpected(infra::Errno{errno});
}

std::expected<void, infra::Errno> remove_dir(const char* path) noexcept {
    if (::rmdir(path) != 0)
        return std::unexpected(infra::Errno{errno});
    return {};
}

PathKind path_kind(const char* path) noexcept {
    struct stat st{};
    if (::stat(path, &st) != 0)
        return PathKind::Absent;
    if (S_ISREG(st.st_mode))
        return PathKind::Regular;
    if (S_ISDIR(st.st_mode))
        return PathKind::Directory;
    return PathKind::Other;
}

std::expected<void, infra::Errno> path_readable(const char* path) noexcept {
    if (::access(path, R_OK) != 0)
        return std::unexpected(infra::Errno{errno});
    return {};
}

std::expected<std::span<char>, infra::Errno> read_link(
    const char* path,
    std::span<char> buf
) noexcept {
    const ::ssize_t n = ::readlink(path, buf.data(), buf.size());
    if (n < 0)
        return std::unexpected(infra::Errno{errno});

    return std::span<char>{buf.data(), buf.data() + n};
}

}
