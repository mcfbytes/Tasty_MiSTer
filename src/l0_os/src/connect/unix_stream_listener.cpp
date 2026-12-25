// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/connect/unix_stream_listener.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <utility>

#include "infra/errno.h"
#include "os/file_create.h"
#include "unix_socket_address.h"

namespace mister::os::connect {
namespace {

enum : int { kBacklog = 16 };

[[nodiscard]] Error errno_at(infra::Errno err) noexcept {
    return err.refusal(Errc::os, ERR_SITE());
}

[[nodiscard]] UserId peer_user(const UniqueFd& fd) noexcept {
    ucred who{};
    socklen_t len = sizeof who;
    if (::getsockopt(fd.get(), SOL_SOCKET, SO_PEERCRED, &who, &len) != 0)
        return UserId{};
    return UserId{who.uid};
}

}

UnixStreamListener::UnixStreamListener(UniqueFd fd, const infra::PathText& path) noexcept
    : fd_(std::move(fd)),
      path_(path) {}

UnixStreamListener::~UnixStreamListener() {
    if (fd_.valid())
        (void)os::remove_file(path_.c_str());
}

Ex<UnixStreamListener> UnixStreamListener::open(
    std::string_view path,
    infra::FileMode mode
) noexcept {
    const auto address = UnixSocketAddress::of(path);
    infra::PathText stored;
    if (!address || !stored.assign(path))
        return std::unexpected(infra::refused(Errc::bad_format));
    UniqueFd fd{::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)};
    if (!fd.valid())
        return std::unexpected(errno_at(infra::Errno{errno}));
    if (const auto gone = os::remove_file(stored.c_str()); !gone) {
        return std::unexpected(errno_at(gone.error()));
    }
    if (::bind(fd.get(), address->abi(), sizeof(*address)) != 0) {
        return std::unexpected(errno_at(infra::Errno{errno}));
    }

    UnixStreamListener listener{std::move(fd), stored};
    if (::chmod(stored.c_str(), mode.create_mode()) != 0
        || ::listen(listener.fd_.get(), kBacklog) != 0) {
        return std::unexpected(errno_at(infra::Errno{errno}));
    }
    return listener;
}

Ex<std::optional<UnixStreamListener::Peer>> UnixStreamListener::accept() noexcept {
    UniqueFd fd{::accept4(fd_.get(), nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK)};
    if (!fd.valid()) {
        const infra::Errno err{errno};
        if (err == infra::Errno{EAGAIN}
            || err == infra::Errno{EWOULDBLOCK}
            || err == infra::Errno{ECONNABORTED}
            || err == infra::Errno{EINTR}) {
            return std::optional<Peer>{};
        }
        return std::unexpected(errno_at(err));
    }
    const UserId user = peer_user(fd);
    return std::optional<Peer>{Peer{.socket = UnixStreamSocket{std::move(fd)}, .user = user}};
}

}
