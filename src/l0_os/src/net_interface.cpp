// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/net_interface.h"

#include <net/if.h>
#include <net/if_arp.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <algorithm>
#include <cerrno>
#include <span>

#include "if_request.h"
#include "infra/byte_view.h"

namespace mister::os {

namespace {

[[nodiscard]] Ex<::ifreq> asked(
    const infra::UniqueFd& control,
    unsigned long code,
    ::ifreq request,
    infra::ErrorSite at
) noexcept {
    if (::ioctl(control.get(), code, &request) < 0)
        return std::unexpected(infra::errno_error(Errc::os, at, errno));
    return request;
}

[[nodiscard]] Ex<void> done(const Ex<::ifreq>& answer) noexcept {
    if (!answer)
        return std::unexpected(answer.error());
    return {};
}

}

Ex<NetInterface> NetInterface::open(std::string_view name) noexcept {
    static_assert(kNameBytes == IFNAMSIZ);
    infra::UniqueFd control{::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)};
    if (!control.valid())
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    Name kept;
    kept.assign(name);
    return NetInterface{std::move(control), kept};
}

Ex<NetInterface::Index> NetInterface::index() const noexcept {
    const auto got = asked(control_, SIOCGIFINDEX, detail::request_for(name_.view()), ERR_SITE());
    if (!got)
        return std::unexpected(got.error());
    return Index{got->ifr_ifindex};
}

Ex<MacOctets> NetInterface::hardware_address() const noexcept {
    const auto got = asked(control_, SIOCGIFHWADDR, detail::request_for(name_.view()), ERR_SITE());
    if (!got)
        return std::unexpected(got.error());
    MacOctets octets{};
    const auto field = infra::byte_cast<const std::byte>(
        std::span<const char>(got->ifr_hwaddr.sa_data, octets.size())
    );
    std::copy(field.begin(), field.end(), octets.begin());
    return octets;
}

Ex<void> NetInterface::set_hardware_address(MacOctets address) const noexcept {
    ::ifreq request = detail::request_for(name_.view());
    request.ifr_hwaddr.sa_family = ARPHRD_ETHER;
    const auto field = infra::byte_cast<std::byte>(
        std::span<char>(request.ifr_hwaddr.sa_data, address.size())
    );
    std::copy(address.begin(), address.end(), field.begin());
    return done(asked(control_, SIOCSIFHWADDR, request, ERR_SITE()));
}

Ex<void> NetInterface::raise() const noexcept {
    auto flags = asked(control_, SIOCGIFFLAGS, detail::request_for(name_.view()), ERR_SITE());
    if (!flags)
        return std::unexpected(flags.error());
    if ((flags->ifr_flags & IFF_UP) != 0)
        return {};
    flags->ifr_flags |= IFF_UP;
    return done(asked(control_, SIOCSIFFLAGS, *flags, ERR_SITE()));
}

Ex<void> NetInterface::lower() const noexcept {
    auto flags = asked(control_, SIOCGIFFLAGS, detail::request_for(name_.view()), ERR_SITE());
    if (!flags)
        return std::unexpected(flags.error());
    flags->ifr_flags &= ~IFF_UP;
    return done(asked(control_, SIOCSIFFLAGS, *flags, ERR_SITE()));
}

}
