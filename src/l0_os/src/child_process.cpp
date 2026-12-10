// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/child_process.h"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <vector>

#include "child_spawn.h"
#include "infra/prelude.h"

namespace mister::os {
namespace {

int open_pidfd(::pid_t pid) noexcept {
    return static_cast<int>(::syscall(SYS_pidfd_open, pid, 0));
}

std::unexpected<Error> os_error(infra::ErrorSite site, int e) {
    return std::unexpected(infra::errno_error(Errc::os, site, e));
}

std::vector<char*> terminated(std::span<const char* const> v) {
    std::vector<char*> out;
    out.reserve(v.size() + 1);
    for (const char* s : v)
        out.push_back(const_cast<char*>(s));
    out.push_back(nullptr);
    return out;
}

struct SpawnObjects {
    posix_spawn_file_actions_t fa{};
    posix_spawnattr_t attr{};
    bool fa_ok = false;
    bool attr_ok = false;

    SpawnObjects() noexcept {
        fa_ok = ::posix_spawn_file_actions_init(&fa) == 0;
        attr_ok = ::posix_spawnattr_init(&attr) == 0;
    }

    ~SpawnObjects() {
        if (fa_ok)
            ::posix_spawn_file_actions_destroy(&fa);
        if (attr_ok)
            ::posix_spawnattr_destroy(&attr);
    }

    SpawnObjects(const SpawnObjects&) = delete;
    SpawnObjects& operator=(const SpawnObjects&) = delete;
};

constexpr char kDevNull[] = "/dev/null";

int add_file_actions(
    posix_spawn_file_actions_t& fa,
    const ChildProcessSpec& spec,
    infra::OptRef<const infra::UniqueFd> output
) noexcept {
    int first_closed = kChildKeptFd;
    if (spec.kept_fd >= 0) {
        if (const int rc = ::posix_spawn_file_actions_adddup2(&fa, spec.kept_fd, kChildKeptFd))
            return rc;
        first_closed = kChildKeptFd + 1;
    }
    if (output) {

        if (const int rc = ::posix_spawn_file_actions_adddup2(&fa, output->get(), STDOUT_FILENO))
            return rc;
        if (const int rc = ::posix_spawn_file_actions_adddup2(&fa, output->get(), STDERR_FILENO))
            return rc;
        if (const int
                rc = ::posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, kDevNull, O_RDONLY, 0))
            return rc;
    } else {

        if (const int rc = ::posix_spawn_file_actions_addopen(
                &fa,
                STDIN_FILENO,
                spec.tty.c_str(),
                O_RDWR,
                0
            ))
            return rc;
        if (const int rc = ::posix_spawn_file_actions_adddup2(&fa, STDIN_FILENO, STDOUT_FILENO))
            return rc;
        if (const int rc = ::posix_spawn_file_actions_adddup2(&fa, STDIN_FILENO, STDERR_FILENO))
            return rc;
    }
    return ::posix_spawn_file_actions_addclosefrom_np(&fa, first_closed);
}

[[nodiscard]] Ex<void> check_streams(
    const ChildProcessSpec& spec,
    infra::OptRef<const infra::UniqueFd> output
) noexcept {

    constexpr std::uint32_t kNoSource = 1;
    constexpr std::uint32_t kTwoSources = 2;
    constexpr std::uint32_t kClosedOutput = 3;
    constexpr std::uint32_t kOutputOnKeptFd = 4;
    if (!output) {
        if (spec.tty.empty())
            return std::unexpected(Error{Errc::negotiation, ERR_SITE(), kNoSource});
        return {};
    }
    if (!spec.tty.empty())
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), kTwoSources});
    if (!output->valid())
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), kClosedOutput});
    if (spec.kept_fd >= 0 && output->get() == kChildKeptFd)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), kOutputOnKeptFd});
    return {};
}

[[nodiscard]] Ex<void> add_attributes(posix_spawnattr_t& attr) noexcept {

    return detail::set_child_signal_state(attr, detail::ChildSignalReset::every_signal, true);
}

}

Ex<ChildProcess> ChildProcess::spawn(
    const ChildProcessSpec& spec,
    infra::OptRef<const infra::UniqueFd> output
) {
    if (spec.argv.empty() || spec.argv[0] == nullptr || spec.argv[0][0] != '/') {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }
    if (auto streams = check_streams(spec, output); !streams)
        return std::unexpected(streams.error());
    SpawnObjects o;
    if (!o.fa_ok || !o.attr_ok)
        return os_error(ERR_SITE(), ENOMEM);
    if (const int rc = add_file_actions(o.fa, spec, output))
        return os_error(ERR_SITE(), rc);
    if (auto rc = add_attributes(o.attr); !rc)
        return std::unexpected(rc.error());

    std::vector<char*> argv = terminated(spec.argv);
    std::vector<char*> envp = terminated(spec.envp);
    ::pid_t pid = -1;
    if (const int rc = ::posix_spawn(&pid, argv[0], &o.fa, &o.attr, argv.data(), envp.data()))
        return os_error(ERR_SITE(), rc);

    const int pidfd = open_pidfd(pid);
    if (pidfd < 0) {
        const int e = errno;
        (void)::kill(pid, SIGKILL);
        int st = 0;
        while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {
        }
        return os_error(ERR_SITE(), e);
    }
    return ChildProcess{pid, pidfd};
}

ChildProcess::ChildProcess(ChildProcess&& o) noexcept : pid_(o.pid_), pidfd_(o.pidfd_) {
    o.pid_ = -1;
    o.pidfd_ = -1;
}

ChildProcess& ChildProcess::operator=(ChildProcess&& o) noexcept {
    if (this != &o) {
        release_();
        pid_ = o.pid_;
        pidfd_ = o.pidfd_;
        o.pid_ = -1;
        o.pidfd_ = -1;
    }
    return *this;
}

ChildProcess::~ChildProcess() {
    release_();
}

void ChildProcess::release_() noexcept {
    if (pid_ > 0) {
        (void)::kill(-pid_, SIGKILL);
        (void)::kill(pid_, SIGKILL);
        int st = 0;
        while (::waitpid(pid_, &st, 0) < 0 && errno == EINTR) {
        }
        pid_ = -1;
    }
    if (pidfd_ >= 0) {
        (void)::close(pidfd_);
        pidfd_ = -1;
    }
}

Ex<void> ChildProcess::signal(int sig) noexcept {
    if (pid_ <= 0)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});

    if (::kill(-pid_, sig) == 0)
        return {};
    if (::kill(pid_, sig) == 0)
        return {};
    return os_error(ERR_SITE(), errno);
}

bool ChildProcessExit::WaitStatus::signalled() const noexcept {
    return WIFSIGNALED(v) != 0;
}

ChildProcessExit::ExitStatus ChildProcessExit::WaitStatus::exit_status() const noexcept {
    return ExitStatus{WIFEXITED(v) ? WEXITSTATUS(v) : 0};
}

ChildProcessExit::SignalNumber ChildProcessExit::WaitStatus::signal() const noexcept {
    return SignalNumber{WTERMSIG(v)};
}

ChildProcessExit ChildProcessExit::from_wait_status(WaitStatus status) noexcept {
    if (status.signalled())
        return killed_by(status.signal());
    return exited(status.exit_status());
}

void ChildProcess::abandon() noexcept {
    if (pidfd_ >= 0) {
        (void)::close(pidfd_);
        pidfd_ = -1;
    }
    pid_ = -1;
}

std::optional<ChildProcessExit> ChildProcess::try_reap() noexcept {
    if (pid_ <= 0)
        return std::nullopt;
    int st = 0;
    ::pid_t r = -1;
    do {
        r = ::waitpid(pid_, &st, WNOHANG);
    } while (r < 0 && errno == EINTR);
    if (r == 0)
        return std::nullopt;
    pid_ = -1;
    if (pidfd_ >= 0) {
        (void)::close(pidfd_);
        pidfd_ = -1;
    }
    if (r < 0)
        return ChildProcessExit::failed();
    return ChildProcessExit::from_wait_status(ChildProcessExit::WaitStatus{st});
}

}
