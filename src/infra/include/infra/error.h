// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <expected>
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
);

enum class ErrorSite : std::uint16_t {};

inline constexpr ErrorSite kNoSite{};

[[nodiscard]] constexpr ErrorSite site_at_line(int line) noexcept {
    return static_cast<ErrorSite>(line);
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

[[noreturn]] void fatal(Error e, const char* what);

inline std::unexpected<Error> unimplemented(ErrorSite site) {
    return std::unexpected(Error{Errc::unimplemented, site, 0});
}

}
