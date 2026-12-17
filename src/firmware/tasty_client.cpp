// SPDX-License-Identifier: GPL-3.0-or-later
#include "tasty_client.h"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <span>
#include <string>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"
#include "os/file_create.h"
#include "os/small_file.h"
#include "os/write_all.h"
#include "proto/types.h"
#include "tasty_pid_file.h"

namespace mister::fw {

bool TastyClient::owner_live() const noexcept {
    const auto pid = TastyPidFile{paths_}.pid();
    return pid && owner_.names(*pid) && pid->presence() == os::ProcessId::Presence::Alive;
}

Ex<void> TastyClient::signal_owner() const noexcept {
    const auto pid = TastyPidFile{paths_}.pid();
    if (!pid || !owner_.names(*pid))
        return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
    return pid->terminate();
}

Ex<void> TastyClient::send(std::string_view line) const noexcept {
    constexpr os::OpenFlags kOpenFlags = os::OpenFlags::write_only().nonblocking();
    static_assert(kOpenFlags.open_word() == (O_WRONLY | O_NONBLOCK | O_CLOEXEC));
    const auto guard = os::open_existing(paths_.cmd.c_str(), kOpenFlags);
    if (!guard)
        return std::unexpected(guard.error().refusal(Errc::os, ERR_SITE()));
    char buf[1024];
    if (line.size() >= sizeof buf - 1) {
        return std::unexpected(proto::FileSize{line.size()}.refusal(Errc::bad_format, ERR_SITE()));
    }
    std::memcpy(buf, line.data(), line.size());
    buf[line.size()] = '\n';
    const auto sent = os::write_some(*guard, std::as_bytes(std::span(buf, line.size() + 1)));
    if (!sent)
        return std::unexpected(sent.error());

    if (sent->empty())
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), EAGAIN));
    return {};
}

Ex<std::string> TastyClient::status() const noexcept {
    std::array<char, 1024> buf{};
    const Ex<std::span<char>> got = os::read_small_file(paths_.status.c_str(), buf);
    if (!got)
        return std::unexpected(got.error());
    return std::string(got->data(), got->size());
}

}
