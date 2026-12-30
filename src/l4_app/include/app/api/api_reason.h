// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "infra/prelude.h"

namespace mister::app::api {

enum class ApiReason : std::uint8_t {
    HelloRequired,
    UnsupportedProtocol,
    Stale,
    Superseded,
    NotFound,
    BadFormat,
    Switching,
    CoreFailed,
    SessionActive,
    ConsoleOpen,
    Forbidden,
    Busy,
    Exists,
    Timeout,
    Internal,
    kCount,
};

struct ApiReasonRow {
    ApiReason reason;
    std::string_view name;
    std::string_view message;
};

inline constexpr auto kApiReasons = std::to_array<ApiReasonRow>({
    {ApiReason::HelloRequired, "hello_required", "hello required"},
    {ApiReason::UnsupportedProtocol, "unsupported_protocol", "unsupported protocol"},
    {ApiReason::Stale, "stale", "stale"},
    {ApiReason::Superseded, "superseded", "superseded"},
    {ApiReason::NotFound, "not_found", "not found"},
    {ApiReason::BadFormat, "bad_format", "bad format"},
    {ApiReason::Switching, "switching", "switching"},
    {ApiReason::CoreFailed, "core_failed", "core failed"},
    {ApiReason::SessionActive, "session_active", "session active"},
    {ApiReason::ConsoleOpen, "console_open", "console open"},
    {ApiReason::Forbidden, "forbidden", "forbidden"},
    {ApiReason::Busy, "busy", "busy"},
    {ApiReason::Exists, "exists", "exists"},
    {ApiReason::Timeout, "timeout", "timeout"},
    {ApiReason::Internal, "internal", "internal"},
});
static_assert(infra::rows_are_ordinal(kApiReasons, &ApiReasonRow::reason));

[[nodiscard]] constexpr std::string_view name(ApiReason reason) noexcept {
    return kApiReasons[infra::ordinal(reason)].name;
}

[[nodiscard]] constexpr std::string_view message(ApiReason reason) noexcept {
    return kApiReasons[infra::ordinal(reason)].message;
}

[[nodiscard]] constexpr ApiReason reason_of(Errc why) noexcept {
    switch (why) {
        case Errc::stale:
            return ApiReason::Stale;
        case Errc::cancelled:
            return ApiReason::Superseded;
        case Errc::not_found:
            return ApiReason::NotFound;
        case Errc::bad_format:
        case Errc::mount_failed:
        case Errc::choice_needed:
        case Errc::base_mismatch:
        case Errc::manifest_missing:
        case Errc::manifest_unusable:
        case Errc::manifest_mismatch:
        case Errc::manifest_unknown_map:
            return ApiReason::BadFormat;
        case Errc::negotiation:
        case Errc::would_block:
            return ApiReason::Switching;
        case Errc::core_load:
        case Errc::link_blocks_removed:
        case Errc::link_osd_removed:
        case Errc::link_events_removed:
        case Errc::link_pads_removed:
        case Errc::inherited_run:
            return ApiReason::CoreFailed;
        case Errc::timeout:
            return ApiReason::Timeout;
        case Errc::busy:
            return ApiReason::Busy;
        case Errc::spi_timeout:
        case Errc::spi_nak:
        case Errc::fpga_not_ready:
        case Errc::io:
        case Errc::short_read:
        case Errc::short_write:
        case Errc::bad_confstr:
        case Errc::bad_opcode:
        case Errc::slot_range:
        case Errc::mmap_failed:
        case Errc::uio_open:
        case Errc::dt_missing:
        case Errc::bridge_state:
        case Errc::os:
        case Errc::unimplemented:
        case Errc::aperture_range:
        case Errc::seat_absent:
        case Errc::contract:
        case Errc::link_absent:
        case Errc::dev_mem_renounced:
        case Errc::fabric_memory:
            break;
    }
    return ApiReason::Internal;
}

}
