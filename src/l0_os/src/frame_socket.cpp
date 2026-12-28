// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/frame_socket.h"

#include <arpa/inet.h>
#include <linux/filter.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <linux/if_tun.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <cerrno>
#include <tuple>

#include "frame_filter.h"
#include "if_request.h"
#include "infra/errno.h"
#include "os/file_create.h"
#include "os/write_all.h"

namespace mister::os {

Ex<FrameSocket> FrameSocket::open_packet(NetInterface::Index on, Listening listening) noexcept {
    infra::UniqueFd fd{
        ::socket(AF_PACKET, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, htons(ETH_P_ALL))
    };
    if (!fd.valid())
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    ::sockaddr_ll addr{};
    addr.sll_family = AF_PACKET;
    addr.sll_protocol = htons(ETH_P_ALL);
    addr.sll_ifindex = on.v;
    if (::bind(fd.get(), reinterpret_cast<const ::sockaddr*>(&addr), sizeof addr) < 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    if (listening == Listening::Promiscuous) {
        ::packet_mreq mreq{};
        mreq.mr_ifindex = on.v;
        mreq.mr_type = PACKET_MR_PROMISC;
        (void)::setsockopt(fd.get(), SOL_PACKET, PACKET_ADD_MEMBERSHIP, &mreq, sizeof mreq);
    }

    constexpr int kReceiveBuffer = 4 * 1024 * 1024;
    const int rcvbuf = kReceiveBuffer;
    if (::setsockopt(fd.get(), SOL_SOCKET, SO_RCVBUFFORCE, &rcvbuf, sizeof rcvbuf) < 0)
        (void)::setsockopt(fd.get(), SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof rcvbuf);
    return FrameSocket{std::move(fd), Kind::Packet};
}

Ex<FrameSocket> FrameSocket::open_tap(std::string_view name) noexcept {
    auto opened = open_existing("/dev/net/tun", OpenFlags::read_write().nonblocking());
    if (!opened)
        return std::unexpected(opened.error().refusal(Errc::os, ERR_SITE()));
    ::ifreq request = detail::request_for(name);
    request.ifr_flags = IFF_TAP | IFF_NO_PI;
    if (::ioctl(opened->get(), TUNSETIFF, &request) < 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return FrameSocket{std::move(*opened), Kind::Tap};
}

void FrameSocket::send(std::span<const std::byte> frame) const noexcept {
    if (frame.empty())
        return;
    switch (kind_) {
        case Kind::Packet:
            (void)::send(fd_.get(), frame.data(), frame.size(), MSG_DONTWAIT);
            return;
        case Kind::Tap:

            (void)write_some(fd_, frame);
            return;
    }
}

std::span<std::byte> FrameSocket::receive(std::span<std::byte> into) const noexcept {
    if (kind_ == Kind::Tap) {
        const auto got = read_some(fd_, into);
        if (!got || !*got)
            return {};
        return **got;
    }
    const ::ssize_t n = ::recv(fd_.get(), into.data(), into.size(), MSG_DONTWAIT);
    if (n <= 0)
        return {};
    return into.first(static_cast<std::size_t>(n));
}

void FrameSocket::filter(std::optional<MacOctets> station) const noexcept {
    if (kind_ == Kind::Tap)
        return;
    if (!station) {
        const int dummy = 0;
        (void)::setsockopt(fd_.get(), SOL_SOCKET, SO_DETACH_FILTER, &dummy, sizeof dummy);
        return;
    }
    auto code = detail::station_filter(*station);
    const ::sock_fprog program{.len = std::tuple_size_v<decltype(code)>, .filter = code.data()};
    (void)::setsockopt(fd_.get(), SOL_SOCKET, SO_ATTACH_FILTER, &program, sizeof program);
}

}
