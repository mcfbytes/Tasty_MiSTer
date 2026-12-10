// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/connect/net_detail.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if_arp.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/fixed_str.h"
#include "infra/hex_text.h"
#include "infra/parse_int.h"
#include "infra/prelude.h"
#include "os/connect/hex_digit.h"
#include "os/connect/host_name.h"
#include "os/connect/ipv6_addr.h"
#include "os/connect/mac_addr.h"
#include "os/connect/prefix_len.h"
#include "os/small_file.h"

namespace mister::os::connect {
namespace {

constexpr char kMacSep = ':';
constexpr char kV6Sep = ':';
constexpr char kPathSep = '/';

[[nodiscard]] Error invalid() noexcept {
    return Error{Errc::bad_format, ERR_SITE(), 0};
}

[[nodiscard]] bool is_space(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

[[nodiscard]] std::string_view next_field(std::string_view& rest) noexcept {
    std::size_t at = 0;
    while (at < rest.size() && is_space(rest[at]))
        ++at;
    std::size_t end = at;
    while (end < rest.size() && !is_space(rest[end]))
        ++end;
    const std::string_view field = rest.substr(at, end - at);
    rest.remove_prefix(end);
    return field;
}

[[nodiscard]] std::string_view next_line(std::string_view& rest) noexcept {
    const std::size_t nl = rest.find('\n');
    const std::string_view line = rest.substr(0, nl);
    rest.remove_prefix(nl == std::string_view::npos ? rest.size() : nl + 1);
    return line;
}

[[nodiscard]] std::string_view trimmed(std::string_view text) noexcept {
    while (!text.empty() && is_space(text.back()))
        text.remove_suffix(1);
    while (!text.empty() && is_space(text.front()))
        text.remove_prefix(1);
    return text;
}

[[nodiscard]] std::optional<std::byte> take_hex_octet(std::string_view& rest) noexcept {
    constexpr std::size_t kHexChars = 2;
    if (rest.size() < kHexChars)
        return std::nullopt;
    const auto hi = HexDigit::of(rest[0]);
    const auto lo = HexDigit::of(rest[1]);
    if (!hi || !lo)
        return std::nullopt;
    rest.remove_prefix(kHexChars);
    return HexDigit::octet(*hi, *lo);
}

using NodePath = FixedStr<512, StrFit::Reject>;

[[nodiscard]] std::optional<NodePath> node_path(
    std::initializer_list<std::string_view> parts
) noexcept {
    NodePath path{};
    bool first = true;
    for (const std::string_view part : parts) {
        if (!first && !path.append(std::string_view{&kPathSep, 1}))
            return std::nullopt;
        if (!path.append(part))
            return std::nullopt;
        first = false;
    }
    return path;
}

constexpr std::byte kRouteUp{0x01};
constexpr std::byte kRouteGateway{0x02};

[[nodiscard]] std::optional<Ipv4Addr> route_word(std::string_view hex) noexcept {
    constexpr std::size_t kRouteWordChars = 8;
    if (hex.size() != kRouteWordChars)
        return std::nullopt;
    std::array<std::uint8_t, Ipv4Addr::kOctets> octets{};
    for (auto it = octets.rbegin(); it != octets.rend(); ++it) {
        const std::optional<std::byte> octet = take_hex_octet(hex);
        if (!octet)
            return std::nullopt;
        *it = std::to_integer<std::uint8_t>(*octet);
    }
    return Ipv4Addr::of_octets(octets);
}

[[nodiscard]] std::optional<std::byte> route_flags(std::string_view hex) noexcept {
    constexpr std::size_t kRouteFlagChars = 4;
    if (hex.size() != kRouteFlagChars)
        return std::nullopt;
    if (!take_hex_octet(hex))
        return std::nullopt;
    return take_hex_octet(hex);
}

constexpr std::string_view kLeaseSuffix{".lease"};

struct LeaseFile {
    NodePath path{};
    std::chrono::system_clock::time_point written{};
};

[[nodiscard]] std::chrono::system_clock::time_point mtime_of(const struct stat& st) noexcept {
    const auto since_epoch = std::chrono::seconds{st.st_mtim.tv_sec}
        + std::chrono::nanoseconds{st.st_mtim.tv_nsec};
    return std::chrono::system_clock::time_point{
        std::chrono::duration_cast<std::chrono::system_clock::duration>(since_epoch)
    };
}

[[nodiscard]] bool names_lease_of(std::string_view file, const IfName& ifname) noexcept {
    if (file.size() <= ifname.size() + kLeaseSuffix.size())
        return false;
    if (!file.starts_with(ifname.view()) || !file.ends_with(kLeaseSuffix))
        return false;
    const char after = file[ifname.size()];
    return after == '.' || after == '-';
}

[[nodiscard]] std::optional<LeaseFile> find_lease(
    std::string_view lease_dir,
    const IfName& ifname
) noexcept {
    const std::optional<NodePath> dir_path = node_path({lease_dir});
    if (!dir_path)
        return std::nullopt;
    ::DIR* dir = ::opendir(dir_path->c_str());
    if (dir == nullptr)
        return std::nullopt;
    std::optional<LeaseFile> best{};
    while (const ::dirent* entry = ::readdir(dir)) {
        const std::string_view name{entry->d_name};
        if (!names_lease_of(name, ifname))
            continue;
        const std::optional<NodePath> path = node_path({lease_dir, name});
        if (!path)
            continue;
        struct stat st{};
        if (::stat(path->c_str(), &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        const LeaseFile candidate{.path = *path, .written = mtime_of(st)};
        if (!best || candidate.written > best->written)
            best = candidate;
    }
    ::closedir(dir);
    return best;
}

[[nodiscard]] std::optional<std::string_view> read_attr(
    std::string_view net_class,
    const IfName& ifname,
    const char* attr,
    std::span<char> buf
) noexcept {
    const std::optional<NodePath> path = node_path({net_class, ifname.view(), attr});
    if (!path)
        return std::nullopt;
    const auto got = read_small_file(path->c_str(), buf);
    if (!got)
        return std::nullopt;
    return trimmed(std::string_view{got->data(), got->size()});
}

enum class LinkType : std::uint8_t { Ether, Loopback, Other };

[[nodiscard]] std::optional<LinkType> link_type_of(std::string_view text) noexcept {
    const std::optional<int> arphrd = infra::parse_int<int>(text);
    if (!arphrd)
        return std::nullopt;
    if (*arphrd == ARPHRD_ETHER)
        return LinkType::Ether;
    if (*arphrd == ARPHRD_LOOPBACK)
        return LinkType::Loopback;
    return LinkType::Other;
}

[[nodiscard]] bool has_dir(
    std::string_view net_class,
    const IfName& ifname,
    const char* leaf
) noexcept {
    const std::optional<NodePath> path = node_path({net_class, ifname.view(), leaf});
    struct stat st{};
    return path && ::stat(path->c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

[[nodiscard]] std::optional<NetIfFacts> sysfs_facts(
    std::string_view net_class,
    const IfName& name
) noexcept {
    constexpr std::size_t kAttrMax = 64;
    std::array<char, kAttrMax> buf{};
    const auto type_text = read_attr(net_class, name, "type", buf);
    const auto type = type_text ? link_type_of(*type_text) : std::nullopt;
    if (!type || *type == LinkType::Loopback)
        return std::nullopt;
    NetIfFacts facts{};
    facts.name = name;
    if (has_dir(net_class, name, "wireless"))
        facts.kind = NetIfKind::Wireless;
    else if (*type == LinkType::Ether)
        facts.kind = NetIfKind::Wired;
    const auto oper = read_attr(net_class, name, "operstate", buf);
    const bool oper_up = oper && *oper == "up";
    const auto carrier = read_attr(net_class, name, "carrier", buf);
    facts.link_up = oper_up && carrier && *carrier == "1";
    if (const auto speed = read_attr(net_class, name, "speed", buf)) {
        if (const auto mbps = infra::parse_int<std::int32_t>(*speed))
            facts.speed = LinkSpeed::of_mbps(*mbps);
    }
    if (const auto address = read_attr(net_class, name, "address", buf)) {
        if (const auto mac = MacAddr::parse(*address))
            facts.mac = *mac;
    }
    return facts;
}

void file_ipv6(NetIfFacts& facts, const Ipv6Addr& addr) noexcept {
    for (auto& slot : facts.ipv6) {
        if (!slot) {
            slot = addr;
            return;
        }
    }
    if (addr.is_link_local())
        return;
    for (auto& slot : facts.ipv6) {
        if (slot && slot->is_link_local()) {
            slot = addr;
            return;
        }
    }
}

void order_ipv6(NetIfFacts& facts) noexcept {
    auto& [first, second] = facts.ipv6;
    const bool first_wide = first && !first->is_link_local();
    const bool second_wide = second && !second->is_link_local();
    if (!first_wide && second_wide)
        std::swap(first, second);
}

[[nodiscard]] NetIfFacts* facts_named(std::span<NetIfFacts> facts, std::string_view name) noexcept {
    for (auto& f : facts)
        if (f.name.view() == name)
            return &f;
    return nullptr;
}

void fold_addresses(const ::ifaddrs* list, std::span<NetIfFacts> facts) noexcept {
    for (const ::ifaddrs* ifa = list; ifa != nullptr; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == nullptr || ifa->ifa_name == nullptr)
            continue;
        NetIfFacts* f = facts_named(facts, std::string_view{ifa->ifa_name});
        if (f == nullptr)
            continue;
        if (ifa->ifa_addr->sa_family == AF_INET) {
            if (f->ipv4)
                continue;
            const auto* sin = reinterpret_cast<const ::sockaddr_in*>(ifa->ifa_addr);
            f->ipv4 = Ipv4Addr::of_octets(
                infra::byte_cast<const std::uint8_t>(infra::bytes_of(sin->sin_addr))
            );
            if (ifa->ifa_netmask != nullptr) {
                const auto* mask = reinterpret_cast<const ::sockaddr_in*>(ifa->ifa_netmask);
                f->ipv4_prefix = PrefixLen::of_netmask(ntohl(mask->sin_addr.s_addr));
            }
        } else if (ifa->ifa_addr->sa_family == AF_INET6) {
            const auto* sin6 = reinterpret_cast<const ::sockaddr_in6*>(ifa->ifa_addr);
            file_ipv6(
                *f,
                Ipv6Addr::of_octets(
                    infra::byte_cast<const std::uint8_t>(infra::bytes_of(sin6->sin6_addr))
                )
            );
        }
    }
}

void fold_lease(
    std::string_view lease_dir,
    NetIfFacts& facts,
    std::chrono::system_clock::time_point now
) noexcept {
    if (!facts.ipv4) {
        facts.source = AddrSource::Unknown;
        return;
    }
    facts.source = AddrSource::Static;
    const auto file = find_lease(lease_dir, facts.name);
    if (!file)
        return;

    constexpr std::size_t kLeaseFileMax = 1536;
    std::array<char, kLeaseFileMax> buf{};
    const auto got = read_small_file(file->path.c_str(), buf);
    if (!got)
        return;
    const auto lease = parse_dhcp_lease(
        infra::text_bytes(std::string_view{got->data(), got->size()})
    );
    if (!lease || !(lease->address == *facts.ipv4))
        return;
    facts.source = AddrSource::Dhcp;
    if (!lease->lease_time)
        return;
    const auto age = std::chrono::duration_cast<std::chrono::seconds>(now - file->written);
    facts.lease_left = std::max(*lease->lease_time - age, std::chrono::seconds{0});
}

}

Ex<MacAddr> MacAddr::parse(std::string_view text) noexcept {
    if (text.size() != kTextChars)
        return std::unexpected(invalid());
    MacAddr out;
    std::string_view rest = text;
    for (std::size_t i = 0; i < kOctets; ++i) {
        if (i != 0) {
            if (rest.front() != kMacSep)
                return std::unexpected(invalid());
            rest.remove_prefix(1);
        }
        const std::optional<std::byte> octet = take_hex_octet(rest);
        if (!octet)
            return std::unexpected(invalid());
        out.octets_[i] = std::to_integer<std::uint8_t>(*octet);
    }
    return out;
}

MacAddr::Text MacAddr::text() const noexcept {
    Text out;
    std::size_t at = 0;
    for (std::size_t i = 0; i < kOctets; ++i) {
        if (i != 0)
            out.text_[at++] = kMacSep;
        const infra::HexText pair = infra::HexText::zero_padded(octets_[i]);
        for (const char c : std::string_view{pair.c_str()})
            out.text_[at++] = c;
    }
    out.text_[at] = '\0';
    return out;
}

std::optional<PrefixLen> PrefixLen::of_netmask(std::uint32_t mask_host_order) noexcept {
    const std::uint32_t host_bits = ~mask_host_order;

    if ((host_bits & (host_bits + 1u)) != 0)
        return std::nullopt;
    return of(static_cast<std::uint8_t>(std::countl_one(mask_host_order)));
}

Ipv6Addr Ipv6Addr::of_octets(std::span<const std::uint8_t, kOctets> octets) noexcept {
    Ipv6Addr out;
    std::ranges::copy(octets, out.octets_.begin());
    return out;
}

bool Ipv6Addr::is_link_local() const noexcept {
    constexpr std::byte kFirst{0xFE};
    constexpr std::byte kSecondMask{0xC0};
    constexpr std::byte kSecond{0x80};
    return std::byte{octets_[0]} == kFirst && (std::byte{octets_[1]} & kSecondMask) == kSecond;
}

bool Ipv6Addr::is_private() const noexcept {
    constexpr std::byte kUniqueLocalMask{0xFE};
    constexpr std::byte kUniqueLocal{0xFC};
    return (std::byte{octets_[0]} & kUniqueLocalMask) == kUniqueLocal || is_link_local();
}

Ipv6Addr::Text Ipv6Addr::text() const noexcept {
    constexpr std::size_t kGroupBytes = sizeof(std::uint16_t);
    constexpr std::size_t kGroups = kOctets / kGroupBytes;
    constexpr std::size_t kMinRun = 2;
    const std::span<const std::uint8_t, kOctets> bytes{octets_};
    std::array<std::uint16_t, kGroups> groups{};
    for (std::size_t g = 0; g < kGroups; ++g)
        groups[g] = infra::load_be<std::uint16_t>(
            bytes.subspan(g * kGroupBytes).first<kGroupBytes>()
        );

    std::size_t best_at = kGroups;
    std::size_t best_len = 0;
    for (std::size_t g = 0; g < kGroups;) {
        std::size_t run = 0;
        while (g + run < kGroups && groups[g + run] == 0)
            ++run;
        if (run >= kMinRun && run > best_len) {
            best_at = g;
            best_len = run;
        }
        g += run == 0 ? 1 : run;
    }

    Text out;
    std::size_t at = 0;
    for (std::size_t g = 0; g < kGroups; ++g) {
        if (g == best_at) {
            out.text_[at++] = kV6Sep;
            out.text_[at++] = kV6Sep;
            g += best_len - 1;
            continue;
        }
        if (at != 0 && out.text_[at - 1] != kV6Sep)
            out.text_[at++] = kV6Sep;
        const infra::HexText digits{groups[g]};
        for (const char c : std::string_view{digits.c_str()})
            out.text_[at++] = c;
    }
    out.text_[at] = '\0';
    return out;
}

Ex<HostName> HostName::parse(std::string_view text) noexcept {
    if (text.empty() || text.size() > kMaxBytes)
        return std::unexpected(invalid());
    for (const char c : text) {
        const bool admitted = (c >= 'a' && c <= 'z')
            || (c >= 'A' && c <= 'Z')
            || (c >= '0' && c <= '9')
            || c == '-'
            || c == '.';
        if (!admitted)
            return std::unexpected(invalid());
    }
    HostName out;
    (void)out.text_.assign(text);
    return out;
}

std::optional<Ipv4Addr> parse_default_gateway(
    std::string_view proc_net_route,
    const IfName& ifname
) noexcept {
    std::string_view rest = proc_net_route;
    (void)next_line(rest);
    while (!rest.empty()) {
        std::string_view line = next_line(rest);
        const std::string_view iface = next_field(line);
        const std::string_view destination = next_field(line);
        const std::string_view gateway = next_field(line);
        const std::string_view flags = next_field(line);
        if (iface != ifname.view())
            continue;
        const auto dest = route_word(destination);
        const auto via = route_word(gateway);
        const auto bits = route_flags(flags);
        if (!dest || !via || !bits || *dest != Ipv4Addr{} || *via == Ipv4Addr{})
            continue;
        if ((*bits & kRouteUp) == std::byte{0} || (*bits & kRouteGateway) == std::byte{0})
            continue;
        return *via;
    }
    return std::nullopt;
}

std::span<const Ipv4Addr> parse_resolv_conf(
    std::string_view text,
    std::span<Ipv4Addr> out
) noexcept {
    constexpr std::string_view kNameserver{"nameserver"};
    std::size_t filled = 0;
    std::string_view rest = text;
    while (!rest.empty() && filled < out.size()) {
        std::string_view line = next_line(rest);
        if (next_field(line) != kNameserver)
            continue;
        if (const auto addr = Ipv4Addr::parse(next_field(line)))
            out[filled++] = *addr;
    }
    return out.first(filled);
}

std::optional<DhcpLease> parse_dhcp_lease(std::span<const std::byte> file) noexcept {

    constexpr std::size_t kYiaddrAt = 16;
    constexpr std::size_t kOptionsAt = 236;
    constexpr std::array<std::byte, 4>
        kDhcpCookie{std::byte{0x63}, std::byte{0x82}, std::byte{0x53}, std::byte{0x63}};
    constexpr std::byte kOptionPad{0};
    constexpr std::byte kOptionEnd{255};
    constexpr std::byte kOptionLeaseTime{51};
    constexpr std::size_t kOptionHead = 2;
    constexpr std::uint32_t kLeaseInfinite = 0xFFFFFFFFu;
    if (file.size() < kOptionsAt + kDhcpCookie.size())
        return std::nullopt;
    if (!std::ranges::equal(file.subspan(kOptionsAt, kDhcpCookie.size()), kDhcpCookie))
        return std::nullopt;
    DhcpLease out{};
    out.address = Ipv4Addr::of_octets(
        infra::byte_cast<const std::uint8_t>(file.subspan(kYiaddrAt).first<Ipv4Addr::kOctets>())
    );
    std::span<const std::byte> options = file.subspan(kOptionsAt + kDhcpCookie.size());
    while (!options.empty()) {
        const std::byte code = options.front();
        if (code == kOptionEnd)
            break;
        if (code == kOptionPad) {
            options = options.subspan(1);
            continue;
        }
        if (options.size() < kOptionHead)
            return std::nullopt;
        const std::size_t length = std::to_integer<std::size_t>(options[1]);
        if (options.size() < kOptionHead + length)
            return std::nullopt;
        if (code == kOptionLeaseTime && length == sizeof(std::uint32_t)) {
            const auto lease = infra::load_be<std::uint32_t>(
                options.subspan(kOptionHead).first<sizeof(std::uint32_t)>()
            );
            if (lease != kLeaseInfinite)
                out.lease_time = std::chrono::seconds{lease};
        }
        options = options.subspan(kOptionHead + length);
    }
    return out;
}

[[nodiscard]] Ex<std::span<const NetIfFacts>> read_interfaces(
    const NetProbePaths& paths,
    std::span<NetIfFacts> out
) noexcept {

    constexpr std::size_t kScanLimit = 16;

    constexpr std::size_t kRouteFileMax = 4096;
    const std::optional<NodePath> class_path = node_path({paths.net_class});
    if (!class_path)
        return std::unexpected(invalid());
    ::DIR* dir = ::opendir(class_path->c_str());
    if (dir == nullptr)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    std::array<NetIfFacts, kScanLimit> found{};
    std::size_t count = 0;
    while (const ::dirent* entry = ::readdir(dir)) {
        if (count == found.size())
            break;
        const std::string_view name{entry->d_name};
        if (name.starts_with('.'))
            continue;
        const auto ifname = IfName::parse(name);
        if (!ifname)
            continue;
        if (const auto facts = sysfs_facts(paths.net_class, *ifname))
            found[count++] = *facts;
    }
    ::closedir(dir);
    const std::span<NetIfFacts> listed{found.data(), count};

    ::ifaddrs* list = nullptr;
    if (::getifaddrs(&list) == -1)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    fold_addresses(list, listed);
    ::freeifaddrs(list);

    std::array<char, kRouteFileMax> route_buf{};
    std::string_view route{};
    if (const std::optional<NodePath> route_path = node_path({paths.route})) {
        if (const auto got = read_small_file(route_path->c_str(), route_buf))
            route = std::string_view{got->data(), got->size()};
    }
    const auto now = std::chrono::system_clock::now();
    for (auto& facts : listed) {
        order_ipv6(facts);
        facts.gateway = parse_default_gateway(route, facts.name);
        fold_lease(paths.lease_dir, facts, now);
    }

    std::size_t filled = 0;
    for (const bool primary : {true, false}) {
        for (const auto& facts : listed) {
            if (filled == out.size())
                return out;
            if ((facts.kind != NetIfKind::Other) == primary)
                out[filled++] = facts;
        }
    }
    return out.first(filled);
}

std::span<const Ipv4Addr> read_dns(const NetProbePaths& paths, std::span<Ipv4Addr> out) noexcept {

    constexpr std::size_t kResolvFileMax = 4096;
    const std::optional<NodePath> path = node_path({paths.resolv});
    if (!path)
        return {};
    std::array<char, kResolvFileMax> buf{};
    const auto got = read_small_file(path->c_str(), buf);
    if (!got)
        return {};
    return parse_resolv_conf(std::string_view{got->data(), got->size()}, out);
}

[[nodiscard]] Ex<HostName> read_host_name() noexcept {
    std::array<char, HOST_NAME_MAX + 1> buf{};
    if (::gethostname(buf.data(), buf.size() - 1) != 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return HostName::parse(std::string_view{buf.data()});
}

}
