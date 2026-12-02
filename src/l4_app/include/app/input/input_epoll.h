// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/wake_flag.h"
#include "os/epoll_set.h"

namespace mister::app::input {

class InputEpoll {
    TASTY_SEAT_RESIDENT(Input);

public:
    InputEpoll(os::EpollSet epoll, xthread::WakeFlag& hotplug) noexcept
        : epoll_(std::move(epoll)),
          hotplug_(hotplug) {}

    InputEpoll(const InputEpoll&) = delete;
    InputEpoll& operator=(const InputEpoll&) = delete;
    InputEpoll(InputEpoll&&) = delete;
    InputEpoll& operator=(InputEpoll&&) = delete;

    [[nodiscard]] bool readd(int fd) noexcept;

    [[nodiscard]] Ex<void> add(int fd) noexcept;
    void remove(int fd) noexcept;

    [[nodiscard]] bool evict(int fd) noexcept;

    void restart_registrations() noexcept { registered_ = 0; }

    void note_hotplug_consumed() noexcept { rearm_credit_ = kEvictRearmCredit; }

    [[nodiscard]] Ex<void> watch(const xthread::ParkFds& fds) noexcept;

    [[nodiscard]] Ex<os::EpollSet::Ready> wait(infra::ParkTimeout timeout) const noexcept {
        return epoll_.wait(timeout);
    }

    [[nodiscard]] int fd() const noexcept { return epoll_.fd(); }

    [[nodiscard]] int stop_fd() const noexcept { return stop_fd_; }

    [[nodiscard]] infra::OptRef<xthread::WakeFlag> pause_wake() const noexcept {
        return pause_wake_;
    }

    [[nodiscard]] std::uint32_t registered() const noexcept { return registered_; }

private:
    static constexpr std::uint32_t kEvictRearmCredit = 4;

    os::EpollSet epoll_;
    xthread::WakeFlag& hotplug_;
    std::uint32_t registered_ = 0;
    int stop_fd_ = -1;
    infra::OptRef<xthread::WakeFlag> pause_wake_{};
    std::uint32_t rearm_credit_ = kEvictRearmCredit;
};

}
