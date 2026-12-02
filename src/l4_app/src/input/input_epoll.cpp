// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/seat.h"
#include "app/input/input_epoll.h"

namespace mister::app::input {

bool InputEpoll::readd(int fd) noexcept {
    if (!epoll_.readd(fd))
        return false;
    ++registered_;
    return true;
}

Ex<void> InputEpoll::add(int fd) noexcept {
    return epoll_.add(fd);
}

void InputEpoll::remove(int fd) noexcept {
    epoll_.remove(fd);
}

bool InputEpoll::evict(int fd) noexcept {
    if (fd < 0)
        return false;
    epoll_.remove(fd);

    if (registered_ != 0)
        --registered_;
    if (rearm_credit_ != 0) {
        --rearm_credit_;
        hotplug_.request();
    }
    return true;
}

Ex<void> InputEpoll::watch(const xthread::ParkFds& fds) noexcept {
    const int fd[2] = {fds.stop_fd(), fds.wake().fd()};
    for (const int f : fd) {
        if (f < 0)
            return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
        if (auto added = epoll_.add(f); !added)
            return std::unexpected(added.error());
    }
    stop_fd_ = fds.stop_fd();
    pause_wake_ = infra::OptRef<xthread::WakeFlag>{fds.wake()};
    return {};
}

}
