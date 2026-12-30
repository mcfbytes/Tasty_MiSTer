// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/lc_ether_setup.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "cores/mac/decl_rom.h"
#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/indexed_array.h"
#include "infra/stock_scan.h"
#include "proto/status_word.h"
#include "svc/games_home.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::cores::mac {

constinit const LcEtherSetup kLcEtherSetup{};

namespace {

constexpr std::array<std::string_view, 4> kInterfaces{"eth0", "tap0", "macvlan", "eth1"};

constexpr svc::MacAddress kStation{
    .bytes = {
        std::byte{0x08},
        std::byte{0x00},
        std::byte{0x07},
        std::byte{0x4D},
        std::byte{0x4C},
        std::byte{0x00}
    }
};
constexpr std::size_t kCoreByte = 4;
constexpr std::size_t kSuffixByte = 5;

constexpr std::string_view kConfig = "eth.cfg";
constexpr std::string_view kRom = "ethernet.rom";

constexpr std::uint64_t kConfigMax = 64u * 1024u;

[[nodiscard]] std::optional<std::string_view> value_of(
    std::string_view line,
    infra::Prefix key
) noexcept {
    if (!infra::istarts_with(line, key.text))
        return std::nullopt;
    return line.substr(key.text.size());
}

void apply_line(std::string_view line, svc::NicCardSetup& out) noexcept {
    if (const auto name = value_of(line, infra::Prefix{"iface="}); name && !name->empty()) {
        svc::NicCardSetup::Iface iface{};
        if (iface.assign(*name))
            out.iface = iface;
    } else if (const auto mac = value_of(line, infra::Prefix{"mac="})) {
        std::array<std::uint32_t, svc::MacAddress::kBytes> octets{};
        if (infra::stock_scan::scan_hex32s(*mac, ':', octets) != octets.size())
            return;
        for (std::size_t i = 0; i < octets.size(); ++i)
            out.station.bytes[i] = std::byte(octets[i] & 0xFFu);
    } else if (const auto byte = value_of(line, infra::Prefix{"macbyte="})) {
        std::array<std::uint32_t, 1> octet{};
        if (infra::stock_scan::scan_hex32s(*byte, ':', octet) == octet.size())
            out.station.bytes[kCoreByte] = std::byte(octet[0] & 0xFFu);
    } else if (const auto bits = value_of(line, infra::Prefix{"addrbits="})) {
        const int wide = infra::stock_scan::scan_atoi(*bits);
        if (wide == 24)
            out.addresses = svc::GuestAddressBits::Bits24;
        if (wide == 32)
            out.addresses = svc::GuestAddressBits::Bits32;
    }
}

void read_config(const svc::Vfs& vfs, std::string_view dir, svc::NicCardSetup& out) {
    const auto path = vfs.find_in({.dir = dir, .name = kConfig});
    if (!path)
        return;
    const auto bytes = svc::read_bounded(vfs, *path, kConfigMax);
    if (!bytes)
        return;
    std::string_view rest = infra::as_text(std::span<const std::byte>(*bytes));
    while (!rest.empty()) {
        const std::string_view line = infra::next_line(rest);
        apply_line(line.substr(0, line.find('\r')), out);
    }
}

[[nodiscard]] NicSetupVerdict read_rom(
    const svc::Vfs& vfs,
    std::string_view dir,
    svc::NicCardSetup& out
) {
    const auto path = vfs.find_in({.dir = dir, .name = kRom});
    if (!path)
        return NicSetupVerdict::NoRom;

    const auto bytes = svc::read_bounded(vfs, *path, std::uint64_t{svc::NicCardSetup::kRomMax + 1});
    if (!bytes || bytes->size() > svc::NicCardSetup::kRomMax)
        return NicSetupVerdict::BadRom;
    if (!is_declaration_rom(*bytes))
        return NicSetupVerdict::BadRom;
    std::ranges::copy(*bytes, out.rom.begin());
    out.rom_bytes = infra::ByteCount{bytes->size()};
    return NicSetupVerdict::Ready;
}

}

NicChoice LcEtherSetup::choice(const proto::StatusWord& status) const noexcept {
    return NicChoice{
        .link = status.field(kInterface),
        .suffix = status.field(kSuffix),
        .on = status.has(kEthernet)
    };
}

NicSetupVerdict LcEtherSetup::compose(
    const NicChoice& choice,
    const svc::Vfs& vfs,
    std::string_view home,
    svc::NicCardSetup& out
) const {
    out.station = kStation;
    out.station.bytes[kSuffixByte] = std::byte(choice.suffix.v & 0xFu);
    out.addresses = svc::GuestAddressBits::Bits24;
    out.rom_bytes = {};

    (void)out.iface.assign(infra::at_index(kInterfaces, choice.link));
    const std::string dir = svc::find_games_dir(home, vfs);
    read_config(vfs, dir, out);
    return read_rom(vfs, dir, out);
}

}
