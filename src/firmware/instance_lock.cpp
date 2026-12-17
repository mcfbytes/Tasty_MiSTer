// SPDX-License-Identifier: GPL-3.0-or-later
#include "instance_lock.h"

#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#include "infra/file_mode.h"
#include "infra/parse_int.h"
#include "infra/byte_view.h"
#include "infra/decimal_text.h"
#include "infra/errno.h"
#include "os/delay.h"
#include "os/file_create.h"
#include "os/file_lock.h"
#include "os/positioned_io.h"
#include "os/process_id.h"
#include "os/small_file.h"
#include "os/write_all.h"

namespace mister::fw {

namespace {

constexpr std::chrono::milliseconds kRetry{50};

}

std::optional<os::ProcessId> InstanceLock::holder(const char* path) noexcept {
    std::array<char, 32> buf{};
    const auto got = os::read_small_file(path, std::span<char>(buf));
    if (!got)
        return std::nullopt;
    const auto raw = infra::parse_int<int>(infra::trim_line_end(infra::as_text(*got)));
    if (!raw)
        return std::nullopt;
    return os::ProcessId::of(*raw);
}

Ex<InstanceLock> InstanceLock::take(const char* path, std::chrono::milliseconds patience) noexcept {
    constexpr os::OpenFlags kLockFlags = os::OpenFlags::read_write().creating();
    static_assert(kLockFlags.open_word() == (O_RDWR | O_CREAT | O_CLOEXEC));
    auto fd = os::open_created(path, kLockFlags, infra::kSharedFileMode);
    if (!fd)
        return std::unexpected(fd.error().refusal(Errc::os, ERR_SITE()));
    for (std::chrono::milliseconds waited{};; waited += kRetry) {
        const auto locked = os::try_lock(*fd);
        if (locked)
            break;
        const infra::Errno err = locked.error().os_errno();

        if (err == infra::Errno{EINTR})
            continue;
        if (locked.error().code != Errc::busy)
            return std::unexpected(err.refusal(Errc::os, ERR_SITE()));
        if (waited >= patience) {
            return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
        }
        os::sleep_for(kRetry);
    }
    const std::string line = std::to_string(os::ProcessId::self().printed()) + "\n";
    if (os::cut_to_empty(*fd)) {
        (void)os::write_all(*fd, std::as_bytes(std::span<const char>(line)));
    }
    return InstanceLock{std::move(*fd)};
}

Ex<std::optional<InstanceLock>> InstanceLock::claim(const char* path) noexcept {
    auto lock = take(path, kPatience);
    if (lock)
        return std::optional<InstanceLock>{std::move(*lock)};
    if (lock.error().code == Errc::busy) {
        const auto pid = holder(path);
        std::fprintf(
            stderr,
            "mister: another MiSTer (pid %s) holds %s: this one exits without touching "
            "the board\n",
            pid ? infra::DecimalText{pid->printed()}.c_str() : "unknown",
            path
        );
        return std::unexpected(lock.error());
    }
    std::fprintf(
        stderr,
        "mister: %s could not be taken (errno %s): running unguarded\n",
        path,
        infra::DecimalText{lock.error().detail}.c_str()
    );
    return std::optional<InstanceLock>{};
}

}
