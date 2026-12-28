// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <signal.h>
#include <spawn.h>

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/stop_set.h"

namespace mister::os::detail {

[[nodiscard]] inline std::vector<char*> terminated(std::span<const char* const> strings) {
    std::vector<char*> out;
    out.reserve(strings.size() + 1);
    for (const char* s : strings)
        out.push_back(const_cast<char*>(s));
    out.push_back(nullptr);
    return out;
}

enum class ChildSignalReset : std::uint8_t { stop_set, every_signal };

[[nodiscard]] inline Ex<void> set_child_signal_state(
    posix_spawnattr_t& attr,
    ChildSignalReset reset,
    bool new_session
) noexcept {
    sigset_t none;
    sigset_t dfl;
    ::sigemptyset(&none);
    if (reset == ChildSignalReset::every_signal) {
        ::sigfillset(&dfl);
    } else {
        ::sigemptyset(&dfl);
        for (const int sig : os::kStopSignals)
            (void)::sigaddset(&dfl, sig);
    }
    if (const int rc = ::posix_spawnattr_setsigmask(&attr, &none))
        return std::unexpected(infra::errno_error(Errc::io, ERR_SITE(), rc));
    if (const int rc = ::posix_spawnattr_setsigdefault(&attr, &dfl))
        return std::unexpected(infra::errno_error(Errc::io, ERR_SITE(), rc));
    const short flags = new_session
        ? POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF
        : POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
    if (const int rc = ::posix_spawnattr_setflags(&attr, flags))
        return std::unexpected(infra::errno_error(Errc::io, ERR_SITE(), rc));
    return {};
}

class ChildSpawnAttr {
public:
    ChildSpawnAttr(ChildSignalReset reset, bool new_session) noexcept {
        if (const int e = ::posix_spawnattr_init(&attr_); e != 0) {
            err_ = infra::errno_error(Errc::io, ERR_SITE(), e);
            return;
        }
        inited_ = true;
        if (auto e = set_child_signal_state(attr_, reset, new_session); !e)
            err_ = e.error();
    }

    ~ChildSpawnAttr() {
        if (inited_)
            (void)::posix_spawnattr_destroy(&attr_);
    }

    ChildSpawnAttr(const ChildSpawnAttr&) = delete;
    ChildSpawnAttr& operator=(const ChildSpawnAttr&) = delete;

    [[nodiscard]] bool ok() const noexcept { return !err_.has_value(); }

    [[nodiscard]] const Error& error() const noexcept { return *err_; }

    [[nodiscard]] posix_spawnattr_t* get() noexcept { return &attr_; }

private:
    posix_spawnattr_t attr_{};
    std::optional<Error> err_{};
    bool inited_ = false;
};

}
