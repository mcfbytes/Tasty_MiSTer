// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

#include "infra/enum_set.h"
#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

enum class ServiceSwitch : std::uint8_t {
    SshPasswordLogin,
    SshForwarding,
    Ftp,
    FtpAnyUser,
    FtpDropPrivileges,
    FileSharing,
    DetectTimeZone,
    CpuIsolation,
    UsbFullSpeed,
    kCount,
};

enum class SwitchValue : std::uint8_t { Off, On, Stock, Limited, LanOnly, kCount };
using SwitchValues = infra::EnumSet<SwitchValue>;

enum class SwitchStore : std::uint8_t { SecurityConf, PresentMeansOn, PresentMeansOff };

enum class SwitchNeeds : std::uint8_t { Nothing, SecurityReader, SambaConfig };

struct ServiceSwitchInfo {
    ServiceSwitch which = ServiceSwitch::kCount;
    SwitchStore store = SwitchStore::SecurityConf;

    std::string_view name{};
    SwitchValues allowed{};
    SwitchValue stock = SwitchValue::Off;
    bool writable = true;
    SwitchNeeds needs = SwitchNeeds::SecurityReader;
};

inline constexpr std::array<ServiceSwitchInfo, infra::ordinal(ServiceSwitch::kCount)>
    kServiceSwitches{{
        {.which = ServiceSwitch::SshPasswordLogin,
         .name = "ssh_password",
         .allowed = SwitchValues::of({SwitchValue::On, SwitchValue::Off}),
         .stock = SwitchValue::On},
        {.which = ServiceSwitch::SshForwarding,
         .name = "ssh_forwarding",
         .allowed = SwitchValues::of({SwitchValue::Stock, SwitchValue::Limited}),
         .stock = SwitchValue::Stock},
        {.which = ServiceSwitch::Ftp,
         .name = "ftp",
         .allowed = SwitchValues::of({SwitchValue::Stock, SwitchValue::LanOnly, SwitchValue::Off}),
         .stock = SwitchValue::Stock},
        {.which = ServiceSwitch::FtpAnyUser,
         .name = "ftp_allow_any",
         .allowed = SwitchValues::of({SwitchValue::Off, SwitchValue::On}),
         .stock = SwitchValue::Off},
        {.which = ServiceSwitch::FtpDropPrivileges,
         .name = "ftp_drop_caps",
         .allowed = SwitchValues::of({SwitchValue::Off, SwitchValue::On}),
         .stock = SwitchValue::Off},
        {.which = ServiceSwitch::FileSharing,
         .store = SwitchStore::PresentMeansOn,
         .name = "samba.sh",
         .allowed = SwitchValues::of({SwitchValue::Off, SwitchValue::On}),
         .stock = SwitchValue::Off,
         .needs = SwitchNeeds::SambaConfig},
        {.which = ServiceSwitch::DetectTimeZone,
         .store = SwitchStore::PresentMeansOff,
         .name = "timezone.autodetect",
         .allowed = SwitchValues::of({SwitchValue::On, SwitchValue::Off}),
         .stock = SwitchValue::On,
         .needs = SwitchNeeds::Nothing},
        {.which = ServiceSwitch::CpuIsolation,
         .store = SwitchStore::PresentMeansOn,
         .name = "cpu_isolation",
         .allowed = SwitchValues::of({SwitchValue::Off, SwitchValue::On}),
         .stock = SwitchValue::Off,
         .writable = false,
         .needs = SwitchNeeds::Nothing},
        {.which = ServiceSwitch::UsbFullSpeed,
         .store = SwitchStore::PresentMeansOn,
         .name = "usb_full_speed",
         .allowed = SwitchValues::of({SwitchValue::Off, SwitchValue::On}),
         .stock = SwitchValue::Off,
         .writable = false,
         .needs = SwitchNeeds::Nothing},
    }};

consteval bool service_switch_rows_agree() {
    for (const ServiceSwitchInfo& row : kServiceSwitches) {
        if (row.name.empty())
            return false;
        if (!row.allowed.contains(row.stock))
            return false;

        const bool conf = row.store == SwitchStore::SecurityConf;
        if (conf != (row.needs == SwitchNeeds::SecurityReader))
            return false;
    }
    return true;
}

static_assert(
    infra::rows_are_ordinal(kServiceSwitches, &ServiceSwitchInfo::which),
    "kServiceSwitches: row i is ServiceSwitch i"
);
static_assert(
    service_switch_rows_agree(),
    "kServiceSwitches: every row named, its stock value allowed, and only a "
    "security.conf key needs security.sh"
);

[[nodiscard]] constexpr const ServiceSwitchInfo& switch_info(ServiceSwitch s) noexcept {
    return kServiceSwitches[infra::ordinal(s)];
}

struct SwitchState {
    TASTY_SEAT_EXEMPT(component);
    std::optional<SwitchValue> value{};
    friend constexpr bool operator==(SwitchState, SwitchState) = default;
};

enum class StorageDevice : std::uint8_t { SdCard, Usb };

struct ServicesView {
    TASTY_SEAT_EXEMPT(component);
    std::array<SwitchState, infra::ordinal(ServiceSwitch::kCount)> switches{};

    StorageDevice next_storage = StorageDevice::SdCard;

    [[nodiscard]] constexpr SwitchState of(ServiceSwitch s) const noexcept {
        return switches[infra::ordinal(s)];
    }

    friend constexpr bool operator==(const ServicesView&, const ServicesView&) = default;
};

static_assert(std::is_trivially_copyable_v<ServicesView>);

using ServicesViewCell = xthread::Telemetry<ServicesView, SeatTag::Main>;

enum class HostEditVerdict : std::uint8_t {
    Written,
    Unchanged,
    RefusedAbsent,
    RefusedValue,
    WriteFailed,
    kCount,
};

enum class HostEdit : std::uint8_t { Switch, TimeZone, StorageDevice };

[[nodiscard]] constexpr bool moves_root(HostEdit edit, HostEditVerdict verdict) noexcept {
    return edit == HostEdit::StorageDevice
        && (verdict == HostEditVerdict::Written || verdict == HostEditVerdict::Unchanged);
}

}
