// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/device_faces.h"

#include <array>

#include "ui/connect_port.h"
#include "ui/controller_port.h"
#include "ui/page_context.h"
#include "ui/privacy_mask.h"

namespace mister::ui {
namespace {

using app::hd::IconId;
using app::input::DeviceBus;
using app::input::DeviceKind;

struct PlayerFace {
    svc::PlayerIndex player{};
    svc::SettingId lock = svc::SettingId::kCount;
    std::string_view word;
    std::string_view short_word;
};

constexpr std::array<PlayerFace, svc::kMaxPlayers> kPlayerFaces{{
    {svc::kPlayers[0], svc::SettingId::Player1Controller, "Player 1", "P1"},
    {svc::kPlayers[1], svc::SettingId::Player2Controller, "Player 2", "P2"},
    {svc::kPlayers[2], svc::SettingId::Player3Controller, "Player 3", "P3"},
    {svc::kPlayers[3], svc::SettingId::Player4Controller, "Player 4", "P4"},
    {svc::kPlayers[4], svc::SettingId::Player5Controller, "Player 5", "P5"},
    {svc::kPlayers[5], svc::SettingId::Player6Controller, "Player 6", "P6"},
}};

std::optional<PlayerFace> face_of(svc::PlayerIndex player) noexcept {
    for (const PlayerFace& f : kPlayerFaces)
        if (f.player == player)
            return f;
    return std::nullopt;
}

constexpr infra::Percent kLevel1 = *infra::Percent::of(10);
constexpr infra::Percent kLevel2 = *infra::Percent::of(35);
constexpr infra::Percent kLevel3 = *infra::Percent::of(60);
constexpr infra::Percent kLevel4 = *infra::Percent::of(85);

}

const app::input::DeviceRoster* controller_roster(const PageContext& ctx) noexcept {
    return ctx.controllers ? ctx.controllers->roster() : nullptr;
}

IconId device_kind_icon(DeviceKind kind) noexcept {
    switch (kind) {
        case DeviceKind::Gamepad:
            return IconId::Controller;
        case DeviceKind::FightStick:
            return IconId::FightStick;
        case DeviceKind::Wheel:
            return IconId::Wheel;
        case DeviceKind::LightGun:
            return IconId::LightGun;
        case DeviceKind::Keyboard:
            return IconId::Keyboard;
        case DeviceKind::Mouse:
        case DeviceKind::Spinner:
            return IconId::Mouse;
        case DeviceKind::Other:
            break;
    }
    return IconId::Controller;
}

IconId device_bus_icon(DeviceBus bus) noexcept {
    switch (bus) {
        case DeviceBus::Usb:
            return IconId::Usb;
        case DeviceBus::Bluetooth:
            return IconId::Bluetooth;
        case DeviceBus::Other:
            break;
    }
    return IconId::None;
}

std::string_view device_kind_word(DeviceKind kind) noexcept {
    switch (kind) {
        case DeviceKind::Gamepad:
            return "Gamepad";
        case DeviceKind::FightStick:
            return "Arcade stick";
        case DeviceKind::Wheel:
            return "Wheel";
        case DeviceKind::LightGun:
            return "Light gun";
        case DeviceKind::Keyboard:
            return "Keyboard";
        case DeviceKind::Mouse:
            return "Mouse";
        case DeviceKind::Spinner:
            return "Spinner";
        case DeviceKind::Other:
            break;
    }
    return "Other device";
}

std::string_view device_bus_word(DeviceBus bus) noexcept {
    switch (bus) {
        case DeviceBus::Usb:
            return "USB";
        case DeviceBus::Bluetooth:
            return "Bluetooth";
        case DeviceBus::Other:
            break;
    }
    return "Other";
}

std::optional<infra::Percent> device_battery(
    const PageContext& ctx,
    const app::input::RosterEntry& entry
) {
    if (!entry.addr || !ctx.connect)
        return std::nullopt;
    const ConnectViews& views = ctx.connect->views();
    if (!views.devices)
        return std::nullopt;
    for (const auto& row : views.devices->rows) {
        if (!row)
            break;
        if (row->addr == *entry.addr)
            return row->battery;
    }
    return std::nullopt;
}

IconId battery_icon(std::optional<infra::Percent> level) noexcept {
    if (!level)
        return IconId::BatteryUnknown;
    if (*level < kLevel1)
        return IconId::Battery0;
    if (*level < kLevel2)
        return IconId::Battery1;
    if (*level < kLevel3)
        return IconId::Battery2;
    if (*level < kLevel4)
        return IconId::Battery3;
    return IconId::Battery4;
}

std::string device_name_shown(const PageContext& ctx, const app::input::RosterEntry& entry) {
    return device_name_shown(privacy_mask_of(ctx), entry);
}

std::string device_name_shown(const PrivacyMask& mask, const app::input::RosterEntry& entry) {
    const std::string_view name = entry.name.empty() ? device_kind_word(entry.kind)
                                                     : entry.name.view();
    if (entry.bus != DeviceBus::Bluetooth || entry.name.empty())
        return std::string(name);
    return mask.shown(PrivateKind::BtName, name, false);
}

std::string_view player_word(svc::PlayerIndex player) noexcept {
    const std::optional<PlayerFace> f = face_of(player);
    return f ? f->word : std::string_view{};
}

std::optional<std::string_view> player_short_word(svc::PlayerIndex player) noexcept {
    const std::optional<PlayerFace> f = face_of(player);
    if (!f)
        return std::nullopt;
    return f->short_word;
}

svc::SettingId player_lock_key(svc::PlayerIndex player) noexcept {
    const std::optional<PlayerFace> f = face_of(player);
    return f ? f->lock : svc::SettingId::kCount;
}

}
