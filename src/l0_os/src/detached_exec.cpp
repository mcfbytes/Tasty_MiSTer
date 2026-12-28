// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/detached_exec.h"

#include <signal.h>
#include <sys/types.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <vector>

#include "child_spawn.h"
#include "os/stop_set.h"

namespace mister::os {

void restore_signals_for_exec() noexcept {
    constexpr std::array<int, 3> kFatalSignals{SIGSEGV, SIGABRT, SIGBUS};
    struct sigaction dfl{};
    dfl.sa_handler = SIG_DFL;
    (void)::sigemptyset(&dfl.sa_mask);
    for (const int sig : kStopSignals)
        (void)::sigaction(sig, &dfl, nullptr);
    for (const int sig : kFatalSignals)
        (void)::sigaction(sig, &dfl, nullptr);
    sigset_t none;
    (void)::sigemptyset(&none);
    (void)::sigprocmask(SIG_SETMASK, &none, nullptr);
}

Error detach_and_exec(const char* program, std::span<const char* const> argv) noexcept {
    const std::vector<char*> args = detail::terminated(argv);
    const ::pid_t child = ::fork();
    if (child > 0)
        ::_exit(0);
    if (child < 0)
        return infra::errno_error(Errc::os, ERR_SITE(), errno);
    (void)::setsid();

    const ::pid_t grandchild = ::fork();
    if (grandchild > 0)
        ::_exit(0);
    if (grandchild < 0)
        return infra::errno_error(Errc::os, ERR_SITE(), errno);
    restore_signals_for_exec();
    (void)::execv(program, args.data());
    return infra::errno_error(Errc::os, ERR_SITE(), errno);
}

}
