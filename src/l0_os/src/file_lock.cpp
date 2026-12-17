// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/file_lock.h"

#include <sys/file.h>

#include <cerrno>

namespace mister::os {

[[nodiscard]] Ex<void> try_lock(const UniqueFd& fd) noexcept {
    if (::flock(fd.get(), LOCK_EX | LOCK_NB) == 0)
        return {};
    const int err = errno;
    const Errc code = err == EWOULDBLOCK ? Errc::busy : Errc::os;
    return std::unexpected(infra::errno_error(code, ERR_SITE(), err));
}

[[nodiscard]] Ex<void> unlock(const UniqueFd& fd) noexcept {
    if (::flock(fd.get(), LOCK_UN) == 0)
        return {};
    return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
}

}
