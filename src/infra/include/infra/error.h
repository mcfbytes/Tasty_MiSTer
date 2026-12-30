// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <source_location>
#include <string_view>
#include <type_traits>
#include <utility>

namespace mister::infra {

struct Errno;

enum class Errc : std::uint16_t {

    spi_timeout,
    spi_nak,
    fpga_not_ready,

    io,
    not_found,
    short_read,
    short_write,
    bad_format,
    mount_failed,

    bad_confstr,
    bad_opcode,
    slot_range,
    negotiation,

    mmap_failed,
    uio_open,
    dt_missing,
    bridge_state,
    os,

    core_load,
    cancelled,
    would_block,
    timeout,
    unimplemented,

    aperture_range,
    stale,
    busy,
    seat_absent,
    contract,
    choice_needed,
    link_absent,
    dev_mem_renounced,
    base_mismatch,
    fabric_memory,
    manifest_missing,
    manifest_unusable,
    manifest_mismatch,
    manifest_unknown_map,
    link_blocks_removed,
    link_osd_removed,
    link_events_removed,
    link_pads_removed,
    inherited_run,
};

namespace detail {

[[nodiscard]] constexpr std::uint16_t errc_code(Errc e) noexcept {
    return std::to_underlying(e);
}

}

using detail::errc_code;

static_assert(
    detail::errc_code(Errc::unimplemented) == 22
    && detail::errc_code(Errc::aperture_range) == 23
    && detail::errc_code(Errc::stale) == 24
    && detail::errc_code(Errc::busy) == 25
    && detail::errc_code(Errc::seat_absent) == 26
    && detail::errc_code(Errc::contract) == 27
    && detail::errc_code(Errc::choice_needed) == 28
    && detail::errc_code(Errc::link_absent) == 29
    && detail::errc_code(Errc::dev_mem_renounced) == 30
    && detail::errc_code(Errc::base_mismatch) == 31
    && detail::errc_code(Errc::fabric_memory) == 32
    && detail::errc_code(Errc::manifest_missing) == 33
    && detail::errc_code(Errc::manifest_unusable) == 34
    && detail::errc_code(Errc::manifest_mismatch) == 35
    && detail::errc_code(Errc::manifest_unknown_map) == 36
    && detail::errc_code(Errc::link_blocks_removed) == 37
    && detail::errc_code(Errc::link_osd_removed) == 38
    && detail::errc_code(Errc::link_events_removed) == 39
    && detail::errc_code(Errc::link_pads_removed) == 40
    && detail::errc_code(Errc::inherited_run) == 41
);

enum class ErrorSite : std::uint16_t {};

inline constexpr ErrorSite kNoSite{};

[[nodiscard]] constexpr ErrorSite site_at_line(int line) noexcept {
    return static_cast<ErrorSite>(line);
}

[[nodiscard]] constexpr unsigned line_of(ErrorSite site) noexcept {
    return static_cast<unsigned>(site);
}

[[nodiscard]] constexpr ErrorSite site_of(const std::source_location& at) noexcept {
    return static_cast<ErrorSite>(at.line());
}

struct Error {
    Errc code;
    ErrorSite site;
    std::uint32_t detail;

    [[nodiscard]] constexpr Errno os_errno() const noexcept;

    friend constexpr bool operator==(const Error&, const Error&) = default;
};

static_assert(std::is_trivially_copyable_v<Error> && sizeof(Error) == 8);

template <class T>
using Ex = std::expected<T, Error>;

#define ERR_SITE() (::mister::infra::site_at_line(__LINE__))

[[nodiscard]] constexpr Error errno_error(Errc errc, ErrorSite at, int err) noexcept {
    return Error{errc, at, static_cast<std::uint32_t>(err)};
}

[[nodiscard]] constexpr Error refused(
    Errc code,
    std::source_location at = std::source_location::current()
) noexcept {
    return Error{code, site_of(at), 0};
}

namespace detail {

inline constexpr auto kErrcNames = std::to_array<std::pair<Errc, std::string_view>>({
    {Errc::spi_timeout, "spi_timeout"},
    {Errc::spi_nak, "spi_nak"},
    {Errc::fpga_not_ready, "fpga_not_ready"},
    {Errc::io, "io"},
    {Errc::not_found, "not_found"},
    {Errc::short_read, "short_read"},
    {Errc::short_write, "short_write"},
    {Errc::bad_format, "bad_format"},
    {Errc::mount_failed, "mount_failed"},
    {Errc::bad_confstr, "bad_confstr"},
    {Errc::bad_opcode, "bad_opcode"},
    {Errc::slot_range, "slot_range"},
    {Errc::negotiation, "negotiation"},
    {Errc::mmap_failed, "mmap_failed"},
    {Errc::uio_open, "uio_open"},
    {Errc::dt_missing, "dt_missing"},
    {Errc::bridge_state, "bridge_state"},
    {Errc::os, "os"},
    {Errc::core_load, "core_load"},
    {Errc::cancelled, "cancelled"},
    {Errc::would_block, "would_block"},
    {Errc::timeout, "timeout"},
    {Errc::unimplemented, "unimplemented"},
    {Errc::aperture_range, "aperture_range"},
    {Errc::stale, "stale"},
    {Errc::busy, "busy"},
    {Errc::seat_absent, "seat_absent"},
    {Errc::contract, "contract"},
    {Errc::choice_needed, "choice_needed"},
    {Errc::link_absent, "link_absent"},
    {Errc::dev_mem_renounced, "dev_mem_renounced"},
    {Errc::base_mismatch, "base_mismatch"},
    {Errc::fabric_memory, "fabric_memory"},
    {Errc::manifest_missing, "manifest_missing"},
    {Errc::manifest_unusable, "manifest_unusable"},
    {Errc::manifest_mismatch, "manifest_mismatch"},
    {Errc::manifest_unknown_map, "manifest_unknown_map"},
    {Errc::link_blocks_removed, "link_blocks_removed"},
    {Errc::link_osd_removed, "link_osd_removed"},
    {Errc::link_events_removed, "link_events_removed"},
    {Errc::link_pads_removed, "link_pads_removed"},
    {Errc::inherited_run, "inherited_run"},
});

[[nodiscard]] consteval bool errc_names_are_ordinal() {
    if (kErrcNames.size() != std::size_t{errc_code(Errc::inherited_run)} + 1)
        return false;
    for (std::size_t i = 0; i < kErrcNames.size(); ++i) {
        if (std::size_t{errc_code(kErrcNames[i].first)} != i || kErrcNames[i].second.empty())
            return false;
    }
    return true;
}

static_assert(errc_names_are_ordinal(), "Errc changed: name it in kErrcNames at its wire value");

}

[[nodiscard]] constexpr std::optional<std::string_view> errc_name(Errc e) noexcept {
    const std::size_t at = errc_code(e);
    if (at >= detail::kErrcNames.size())
        return std::nullopt;
    return detail::kErrcNames[at].second;
}

static_assert(refused(Errc::busy).code == Errc::busy && refused(Errc::busy).detail == 0);
static_assert(
    errc_name(Errc::bad_format) == "bad_format" && errc_name(Errc::base_mismatch) == "base_mismatch"
);

[[noreturn]] void fatal(Error e, const char* what);

inline std::unexpected<Error> unimplemented(ErrorSite site) {
    return std::unexpected(Error{Errc::unimplemented, site, 0});
}

}
