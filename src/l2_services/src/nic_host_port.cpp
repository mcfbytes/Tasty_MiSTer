// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/nic_host_port.h"

#include <limits.h>
#include <time.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <string>
#include <utility>

#include "infra/ascii.h"
#include "infra/hex_text.h"
#include "os/delay.h"
#include "os/dir_walk.h"
#include "os/file_create.h"
#include "os/net_interface.h"
#include "os/run_sync.h"

namespace mister::svc {

namespace {

constexpr std::chrono::milliseconds kDhcpcdSettle{300};

constexpr std::string_view kProbeName = "nicprobe";

[[nodiscard]] MacAddress address_of(const os::NetInterface& link) noexcept {
    const auto octets = link.hardware_address();
    return octets ? MacAddress{.bytes = *octets} : MacAddress{};
}

bool run_cmd(const std::string& cmd) {
    const std::array<const char*, 3> argv{"/bin/sh", "-c", cmd.c_str()};
    const auto rc = os::run_sync(argv);
    return rc && rc->succeeded();
}

void offload(std::string_view iface, bool on) {
    const char* const v = on ? "on" : "off";
    std::string cmd = "ethtool -K ";
    cmd += iface;
    for (const char* f : {" gro ", " lro ", " gso ", " tso "}) {
        cmd += f;
        cmd += v;
    }
    cmd += " 2>/dev/null";
    (void)run_cmd(cmd);
}

void offload_lowers(std::string_view iface, int depth) {
    constexpr int kLowerDepth = 2;
    if (depth >= kLowerDepth)
        return;
    std::string dir{"/sys/class/net/"};
    dir += iface;
    auto walk = os::DirWalk::open(dir.c_str());
    if (!walk)
        return;
    for (auto entry = walk->next(); entry && *entry; entry = walk->next()) {
        const auto lower = infra::strip_prefix((*entry)->name, infra::Prefix{"lower_"});
        if (!lower)
            continue;
        offload(*lower, false);
        offload_lowers(*lower, depth + 1);
    }
}

void set_iface_mac(std::string_view iface, const MacAddress& mac) {
    const auto link = os::NetInterface::open(iface);
    if (!link)
        return;
    (void)link->lower();
    (void)link->set_hardware_address(mac.bytes);
    (void)link->raise();
}

[[nodiscard]] std::string mac_text(const MacAddress& m) {
    std::string out;
    for (const std::byte b : m.bytes) {
        if (!out.empty())
            out += ':';
        out += infra::HexText::zero_padded(std::to_integer<std::uint8_t>(b)).c_str();
    }
    return out;
}

}

bool NicHostPort::supports(NicLink link) {
    TASTY_SEAT_BODY(NicHostPort);
    switch (link) {
        case NicLink::Eth1: {
            const auto second = os::NetInterface::open(NicLinkPlan::kSecond);
            return second && second->index().has_value();
        }
        case NicLink::Tap:

            if (tap_probe_ == Probe::Unknown) {
                const auto fd = os::open_existing("/dev/net/tun", os::OpenFlags::read_write());
                tap_probe_ = fd ? Probe::Present : Probe::Absent;
            }
            return tap_probe_ == Probe::Present;
        case NicLink::Macvlan:
            if (macvlan_probe_ == Probe::Unknown) {
                std::string add = "ip link add ";
                add += kProbeName;
                add += " link ";
                add += NicLinkPlan::kOnboard;
                add += " type macvlan mode bridge 2>/dev/null";
                const bool ok = run_cmd(add);
                if (ok) {
                    std::string del = "ip link del ";
                    del += kProbeName;
                    del += " 2>/dev/null";
                    (void)run_cmd(del);
                }
                macvlan_probe_ = ok ? Probe::Present : Probe::Absent;
            }
            return macvlan_probe_ == Probe::Present;
        case NicLink::Off:
        case NicLink::Eth0:
            return true;
        case NicLink::kCount:
            break;
    }
    return false;
}

std::optional<MacAddress> NicHostPort::iface_mac(std::string_view iface) {
    TASTY_SEAT_BODY(NicHostPort);
    const auto link = os::NetInterface::open(iface);
    if (!link)
        return std::nullopt;
    const auto octets = link->hardware_address();
    if (!octets)
        return std::nullopt;
    const MacAddress m{.bytes = *octets};
    if (m.low_half_zero())
        return std::nullopt;
    return m;
}

void NicHostPort::prepare(const NicLinkPlan& plan, std::optional<MacAddress> carried) {
    TASTY_SEAT_BODY(NicHostPort);
    switch (plan.delivery) {
        case NicLinkPlan::Delivery::Tap:
            return;
        case NicLinkPlan::Delivery::Direct:
            offload(plan.parent, true);
            if (carried)
                set_iface_mac(plan.iface, *carried);
            return;
        case NicLinkPlan::Delivery::Shared:
            offload(plan.parent, false);
            if (plan.under_too)
                offload_lowers(plan.parent, 0);
            return;
        case NicLinkPlan::Delivery::Macvlan:
            offload(plan.parent, false);
            if (!carried)
                return;
            dhcpcd_deny_(plan.iface);
            if (macvlan_create_(plan, *carried)) {
                created_macvlan_.assign(plan.iface);
            }
            return;
    }
}

MacAddress NicHostPort::host_mac() const noexcept {
    TASTY_SEAT_BODY(NicHostPort);
    return host_mac_;
}

Ex<void> NicHostPort::open(const NicLinkPlan& plan) {
    TASTY_SEAT_BODY(NicHostPort);
    if (plan.delivery == NicLinkPlan::Delivery::Tap)
        return open_tap_(plan.iface);
    using Listening = os::FrameSocket::Listening;
    return open_packet_(plan.iface, plan.shared() ? Listening::Promiscuous : Listening::OwnAddress);
}

Ex<void> NicHostPort::open_tap_(std::string_view iface) {
    auto opened = os::FrameSocket::open_tap(iface);
    if (!opened)
        return std::unexpected(opened.error());
    host_mac_ = MacAddress{};
    if (const auto link = os::NetInterface::open(iface)) {
        host_mac_ = address_of(*link);
        (void)link->raise();
    }
    socket_ = std::move(*opened);
    return {};
}

Ex<void> NicHostPort::open_packet_(std::string_view iface, os::FrameSocket::Listening listening) {
    const auto link = os::NetInterface::open(iface);
    if (!link)
        return std::unexpected(link.error());
    const auto index = link->index();
    if (!index)
        return std::unexpected(index.error());

    host_mac_ = address_of(*link);

    (void)link->raise();
    auto opened = os::FrameSocket::open_packet(*index, listening);
    if (!opened)
        return std::unexpected(opened.error());
    socket_ = std::move(*opened);
    return {};
}

void NicHostPort::filter(std::optional<MacAddress> accept) {
    TASTY_SEAT_BODY(NicHostPort);
    if (socket_)
        socket_->filter(accept ? std::optional{accept->bytes} : std::nullopt);
}

void NicHostPort::send(std::span<const std::byte> frame) {
    TASTY_SEAT_BODY(NicHostPort);
    if (socket_)
        socket_->send(frame);
}

std::span<std::byte> NicHostPort::receive(std::span<std::byte> into) {
    TASTY_SEAT_BODY(NicHostPort);
    if (!socket_)
        return {};
    return socket_->receive(into);
}

void NicHostPort::close() noexcept {
    TASTY_SEAT_BODY(NicHostPort);
    socket_.reset();
    if (!created_macvlan_.empty()) {
        std::string del = "ip link del ";
        del += created_macvlan_;
        del += " 2>/dev/null";
        (void)run_cmd(del);
        created_macvlan_.clear();
    }
}

NicHostSeed NicHostPort::host_seed() {
    TASTY_SEAT_BODY(NicHostPort);
    std::array<char, HOST_NAME_MAX + 1> host{};
    (void)::gethostname(host.data(), host.size() - 1);

    const NicHostSeed pid{static_cast<std::uint32_t>(::getpid())};
    const NicHostSeed now{static_cast<std::uint32_t>(::time(nullptr))};
    return NicHostSeed::of_name(std::string_view(host.data())).folded(pid).folded(now);
}

void NicHostPort::dhcpcd_deny_(std::string_view iface) {
    const std::string cfg = "/etc/dhcpcd.conf";
    const std::string name{iface};
    if (!run_cmd("grep '^denyinterfaces' " + cfg + " 2>/dev/null | grep -qw " + name)) {
        (void)run_cmd(
            "if grep -q '^denyinterfaces ' "
            + cfg
            + " 2>/dev/null; then sed -i "
              "'0,/^denyinterfaces /s//denyinterfaces "
            + name
            + " /' "
            + cfg
            + "; else printf 'denyinterfaces "
            + name
            + "\\n' >> "
            + cfg
            + "; fi"
        );
        (void)run_cmd("killall dhcpcd 2>/dev/null; dhcpcd 2>/dev/null &");
        os::sleep_for(kDhcpcdSettle);
    }
    (void)run_cmd("ip addr flush dev " + name + " 2>/dev/null");
}

bool NicHostPort::macvlan_create_(const NicLinkPlan& plan, const MacAddress& mac) {
    const std::string child{plan.iface};
    (void)run_cmd("ip link del " + child + " 2>/dev/null");
    if (!run_cmd(
            "ip link add "
            + child
            + " link "
            + std::string{plan.parent}
            + " address "
            + mac_text(mac)
            + " type macvlan mode bridge"
        )) {
        return false;
    }
    (void)run_cmd("ip link set " + child + " up");
    (void)run_cmd("ip addr flush dev " + child);
    return true;
}

}
