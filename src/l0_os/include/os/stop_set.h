// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <pthread.h>
#include <signal.h>

#include <array>

namespace mister::os {

inline constexpr std::array<int, 5> kStopSignals{SIGINT, SIGTERM, SIGQUIT, SIGHUP, SIGPIPE};

inline void block_stop_signals() noexcept {
    sigset_t set;
    ::sigemptyset(&set);
    for (const int sig : kStopSignals)
        (void)::sigaddset(&set, sig);
    (void)::pthread_sigmask(SIG_BLOCK, &set, nullptr);
}

}
