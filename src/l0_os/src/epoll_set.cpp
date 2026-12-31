// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/epoll_set.h"

#include <cerrno>
#include <cstddef>
#include <span>
#include <utility>

#include "infra/prelude.h"

namespace mister::os {
namespace {

[[nodiscard]] epoll_event record_of(EpollSet::Interest interest) noexcept {
    epoll_event ev{};
    switch (interest) {
        case EpollSet::Interest::None:
            break;
        case EpollSet::Interest::Read:
            ev.events = EPOLLIN;
            break;
        case EpollSet::Interest::Write:
            ev.events = EPOLLOUT;
            break;
        case EpollSet::Interest::ReadWrite:
            ev.events = EPOLLIN | EPOLLOUT;
            break;
    }
    return ev;
}

}

Ex<EpollSet> EpollSet::create() noexcept {
    UniqueFd fd{::epoll_create1(EPOLL_CLOEXEC)};
    if (!fd.valid())
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return EpollSet{std::move(fd)};
}

Ex<void> EpollSet::add(int fd) const noexcept {
    epoll_event ev = record_of(Interest::Read);
    ev.data.fd = fd;
    if (::epoll_ctl(fd_.get(), EPOLL_CTL_ADD, fd, &ev) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

Ex<void> EpollSet::set_interest(int fd, Interest interest) const noexcept {
    epoll_event ev = record_of(interest);
    ev.data.fd = fd;
    if (::epoll_ctl(fd_.get(), EPOLL_CTL_MOD, fd, &ev) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

Ex<void> EpollSet::readd(int fd) const noexcept {
    remove(fd);
    return add(fd);
}

void EpollSet::remove(int fd) const noexcept {
    epoll_event ev{};
    (void)::epoll_ctl(fd_.get(), EPOLL_CTL_DEL, fd, &ev);
}

Ex<EpollSet::Ready> EpollSet::wait(infra::ParkTimeout timeout) const noexcept {
    std::array<epoll_event, kMaxReady> raw{};
    const int n = ::epoll_wait(fd_.get(), raw.data(), kMaxReady, timeout.count());
    if (n < 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    Ready ready;
    auto slot = ready.slots_.begin();
    for (const epoll_event& e : std::span(raw).first(static_cast<std::size_t>(n)))
        *slot++ = Event{e};
    return ready;
}

}
