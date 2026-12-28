// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/types.h>

#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"
#include "os/child_process_exit.h"
#include "os/process_id.h"

namespace mister::os {

inline constexpr int kChildKeptFd = 3;

struct ChildProcessSpec {
    std::span<const char* const> argv;
    std::span<const char* const> envp;
    infra::PathText tty{};
    int kept_fd = -1;
};

[[nodiscard]] std::vector<const char*> inherited_env();

class ChildProcess {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] static Ex<ChildProcess> spawn(
        const ChildProcessSpec& spec,
        infra::OptRef<const infra::UniqueFd> output = {}
    );

    ChildProcess(ChildProcess&& o) noexcept;
    ChildProcess& operator=(ChildProcess&& o) noexcept;
    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;

    ~ChildProcess();

    [[nodiscard]] std::optional<ProcessId> pid() const noexcept { return ProcessId::of(pid_); }

    [[nodiscard]] int pidfd() const noexcept { return pidfd_.get(); }

    [[nodiscard]] bool reaped() const noexcept { return pid_ <= 0; }

    [[nodiscard]] Ex<void> signal(int sig) noexcept;

    [[nodiscard]] std::optional<ChildProcessExit> try_reap() noexcept;

    void abandon() noexcept;

private:
    ChildProcess(::pid_t pid, infra::UniqueFd pidfd) noexcept
        : pid_(pid),
          pidfd_(std::move(pidfd)) {}

    void release_() noexcept;

    ::pid_t pid_ = -1;
    infra::UniqueFd pidfd_;
};

}
