// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "app/hd/icon_id.h"
#include "infra/message_sum.h"
#include "ui/page_id.h"

namespace mister::ui {

enum class SettingGroup : std::uint8_t {
    Hub,
    Picture,
    PictureColour,
    PictureFilters,
    PictureAnalog,
    PictureMore,
    PictureCec,
    Sound,
    Controllers,
    ControllersDevices,
    ControllersPlayers,
    ControllersBluetooth,
    ControllersAutofire,
    ControllersPointer,
    ControllersMore,
    Network,
    Storage,
    MenuStartup,
    MenuLook,
    MenuIdle,
    MenuLock,
    MenuMore,
    MenuAnalog,
    System,
    SystemDeveloper,
    SystemAlphabetical,
    SystemUnwired,
    SystemRestart,
    CoreOverrides,
    Find,
    Changed,
    kCount,
};

struct SettingGroupInfo {
    enum class Drawn : std::uint8_t { Generic, Plan, Unbuilt };

    SettingGroup group = SettingGroup::kCount;
    std::string_view title{};
    app::hd::IconId icon = app::hd::IconId::None;
    SettingGroup parent = SettingGroup::kCount;
    Drawn drawn = Drawn::Generic;
    PageId page = PageId::HdSettingsGroup;

    bool specialised = false;
};

inline constexpr auto kSettingGroups = std::to_array<SettingGroupInfo>({
    {.group = SettingGroup::Hub,
     .title = "Settings",
     .icon = app::hd::IconId::Settings,
     .drawn = SettingGroupInfo::Drawn::Plan,
     .page = PageId::HdSettings},
    {.group = SettingGroup::Picture,
     .title = "Picture",
     .icon = app::hd::IconId::Picture,
     .parent = SettingGroup::Hub},
    {.group = SettingGroup::PictureColour, .title = "Colour", .parent = SettingGroup::Picture},
    {.group = SettingGroup::PictureFilters,
     .title = "Filters & masks",
     .parent = SettingGroup::Picture},
    {.group = SettingGroup::PictureAnalog,
     .title = "Analog output",
     .parent = SettingGroup::Picture},
    {.group = SettingGroup::PictureMore,
     .title = "More picture options",
     .parent = SettingGroup::Picture},
    {.group = SettingGroup::PictureCec, .title = "HDMI-CEC", .parent = SettingGroup::PictureMore},
    {.group = SettingGroup::Sound,
     .title = "Sound",
     .icon = app::hd::IconId::Sound,
     .parent = SettingGroup::Hub},
    {.group = SettingGroup::Controllers,
     .title = "Controllers",
     .icon = app::hd::IconId::Controller,
     .parent = SettingGroup::Hub,
     .drawn = SettingGroupInfo::Drawn::Plan,
     .page = PageId::HdControllers},
    {.group = SettingGroup::ControllersDevices,
     .title = "Devices",
     .icon = app::hd::IconId::Controller,
     .parent = SettingGroup::Controllers,
     .drawn = SettingGroupInfo::Drawn::Plan,
     .page = PageId::HdControllerDevices},
    {.group = SettingGroup::ControllersPlayers,
     .title = "Players",
     .icon = app::hd::IconId::PlayerChip,
     .parent = SettingGroup::Controllers,
     .drawn = SettingGroupInfo::Drawn::Plan,
     .page = PageId::HdControllerPlayers},
    {.group = SettingGroup::ControllersBluetooth,
     .title = "Bluetooth",
     .icon = app::hd::IconId::Bluetooth,
     .parent = SettingGroup::Controllers,
     .drawn = SettingGroupInfo::Drawn::Plan,
     .page = PageId::Bluetooth},
    {.group = SettingGroup::ControllersAutofire,
     .title = "Autofire",
     .parent = SettingGroup::Controllers},
    {.group = SettingGroup::ControllersPointer,
     .title = "Mouse, spinner & gun",
     .parent = SettingGroup::Controllers},
    {.group = SettingGroup::ControllersMore,
     .title = "More input options",
     .parent = SettingGroup::Controllers},
    {.group = SettingGroup::Network,
     .title = "Network",
     .icon = app::hd::IconId::Network,
     .parent = SettingGroup::Hub,
     .drawn = SettingGroupInfo::Drawn::Plan,
     .page = PageId::Network},
    {.group = SettingGroup::Storage,
     .title = "Storage",
     .icon = app::hd::IconId::Storage,
     .parent = SettingGroup::Hub},
    {.group = SettingGroup::MenuStartup,
     .title = "Menu & startup",
     .icon = app::hd::IconId::MenuPanel,
     .parent = SettingGroup::Hub},
    {.group = SettingGroup::MenuLook,
     .title = "Look",
     .parent = SettingGroup::MenuStartup,
     .drawn = SettingGroupInfo::Drawn::Plan,
     .page = PageId::HdDisplay},
    {.group = SettingGroup::MenuIdle, .title = "Idle & power", .parent = SettingGroup::MenuStartup},
    {.group = SettingGroup::MenuLock,
     .title = "Menu lock",
     .parent = SettingGroup::MenuStartup,
     .specialised = true},
    {.group = SettingGroup::MenuMore,
     .title = "More menu options",
     .parent = SettingGroup::MenuStartup},
    {.group = SettingGroup::MenuAnalog,
     .title = "Analog display menu",
     .parent = SettingGroup::MenuStartup},
    {.group = SettingGroup::System,
     .title = "System",
     .icon = app::hd::IconId::System,
     .parent = SettingGroup::Hub},
    {.group = SettingGroup::SystemDeveloper, .title = "Developer", .parent = SettingGroup::System},
    {.group = SettingGroup::SystemAlphabetical,
     .title = "All settings A-Z",
     .parent = SettingGroup::System,
     .specialised = true},
    {.group = SettingGroup::SystemUnwired,
     .title = "Not implemented settings",
     .parent = SettingGroup::SystemDeveloper,
     .specialised = true},
    {.group = SettingGroup::SystemRestart, .title = "Restart", .parent = SettingGroup::System},
    {.group = SettingGroup::CoreOverrides,
     .title = "Overrides for this core",
     .drawn = SettingGroupInfo::Drawn::Unbuilt,
     .page = PageId::None},
    {.group = SettingGroup::Find,
     .title = "Find a setting",
     .icon = app::hd::IconId::Search,
     .parent = SettingGroup::Hub,
     .specialised = true},
    {.group = SettingGroup::Changed,
     .title = "Changed settings",
     .icon = app::hd::IconId::Changes,
     .parent = SettingGroup::Hub,
     .specialised = true},
});

consteval bool setting_groups_are_ordinal() {
    if (kSettingGroups.size() != infra::ordinal(SettingGroup::kCount))
        return false;
    for (std::size_t i = 0; i < kSettingGroups.size(); ++i)
        if (infra::ordinal(kSettingGroups[i].group) != i)
            return false;
    return true;
}

static_assert(setting_groups_are_ordinal(), "kSettingGroups: row i is SettingGroup i");

[[nodiscard]] constexpr const SettingGroupInfo& group_info(SettingGroup g) noexcept {
    return kSettingGroups[infra::ordinal(g)];
}

struct SettingShortPage {
    SettingGroup group = SettingGroup::kCount;
};

inline constexpr std::array<SettingShortPage, 0> kShortPages{};

[[nodiscard]] constexpr bool is_short_page(SettingGroup g) noexcept {
    for (const SettingShortPage& s : kShortPages)
        if (s.group == g)
            return true;
    return false;
}

}
