// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/message_sum.h"
#include "ui/osd_tree.h"
#include "ui/page_arg.h"
#include "ui/page_id.h"

namespace mister::ui {

enum class PageBuilder : std::uint8_t { None, MakePage, FreeFactory };

struct PageHome {
    PageId id;
    PageBuilder builder;
    std::optional<std::string_view> owner;
    PageArg::Kind takes = PageArg::Kind::None;
    OsdTree tree = OsdTree::Classic;
};

inline constexpr std::array<PageHome, static_cast<std::size_t>(PageId::kCount)> kPageHome{{
    {PageId::None, PageBuilder::None, std::nullopt},
    {PageId::Info, PageBuilder::FreeFactory, "InfoPage", PageArg::Kind::None, OsdTree::Shared},
    {PageId::Progress,
     PageBuilder::FreeFactory,
     "ProgressPage",
     PageArg::Kind::None,
     OsdTree::Shared},
    {PageId::Confirm, PageBuilder::MakePage, "ConfirmPage", PageArg::Kind::None, OsdTree::Shared},
    {PageId::Unlock, PageBuilder::None, std::nullopt},
    {PageId::SelectIni, PageBuilder::MakePage, "SelectIniPage"},
    {PageId::Browser, PageBuilder::MakePage, "BrowserPage", PageArg::Kind::None, OsdTree::Shared},
    {PageId::Recents, PageBuilder::None, std::nullopt},
    {PageId::Cheats, PageBuilder::MakePage, "CheatsPage"},
    {PageId::About, PageBuilder::MakePage, "AboutPage"},
    {PageId::System, PageBuilder::MakePage, "SystemPage"},
    {PageId::Common, PageBuilder::None, std::nullopt},
    {PageId::Misc, PageBuilder::MakePage, "MiscPage"},
    {PageId::VideoProc, PageBuilder::MakePage, "VideoProcPage"},
    {PageId::Uart, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Shared},
    {PageId::UartMode, PageBuilder::MakePage, "UartModePage"},
    {PageId::UartBaud, PageBuilder::MakePage, "UartBaudPage"},
    {PageId::ScriptRun,
     PageBuilder::MakePage,
     "ScriptRunPage",
     PageArg::Kind::None,
     OsdTree::Shared},
    {PageId::FbTerminal,
     PageBuilder::MakePage,
     "FbTerminalPage",
     PageArg::Kind::None,
     OsdTree::Shared},
    {PageId::CoreOptions, PageBuilder::MakePage, "CoreOptionsPage", PageArg::Kind::Submenu},
    {PageId::ArcadeDip, PageBuilder::MakePage, "DipsPage"},
    {PageId::CoreSettings, PageBuilder::MakePage, "CoreSettingsPage", PageArg::Kind::Submenu},
    {PageId::ConfigSlots, PageBuilder::MakePage, "ConfigSlotsPage", PageArg::Kind::SlotsMode},
    {PageId::JoyMap, PageBuilder::MakePage, "JoyMapPage"},
    {PageId::KbdMap,
     PageBuilder::MakePage,
     "HdKbdRemapPage",
     PageArg::Kind::Device,
     OsdTree::Shared},
    {PageId::LightGunCal,
     PageBuilder::MakePage,
     "HdGunCalPage",
     PageArg::Kind::Device,
     OsdTree::Shared},
    {PageId::AdvancedMapList,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Device,
     OsdTree::Shared},
    {PageId::AdvancedMapEdit,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Rule,
     OsdTree::Shared},
    {PageId::AdvancedMapButtons,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Rule,
     OsdTree::Hd},
    {PageId::AdvancedMapCapture,
     PageBuilder::MakePage,
     "HdAdvancedCapturePage",
     PageArg::Kind::Rule,
     OsdTree::Hd},
    {PageId::Mt32Pi, PageBuilder::MakePage, "HdListPage", PageArg::Kind::Submenu, OsdTree::Hd},
    {PageId::HdMenu, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdCoreSettings,
     PageBuilder::MakePage,
     "CoreOptionsPage",
     PageArg::Kind::Submenu,
     OsdTree::Hd},
    {PageId::HdCoreAbout, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdSettings, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdControllers, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdDisplay, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdAbout, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdMedia, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdSlotSheet, PageBuilder::MakePage, "HdListPage", PageArg::Kind::Slot, OsdTree::Hd},
    {PageId::HdRecentGames, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::TextEntry,
     PageBuilder::MakePage,
     "TextEntryPage",
     PageArg::Kind::None,
     OsdTree::Shared},
    {PageId::Network, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::WifiNetworks, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::WifiSaved, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::WifiAdvanced, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::CountryPick, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::Bluetooth, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::BtPair, PageBuilder::MakePage, "HdListPage", PageArg::Kind::Pair, OsdTree::Hd},
    {PageId::BtDevices, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::Indicators, PageBuilder::FreeFactory, "IndicatorPage"},
    {PageId::MountRefusal, PageBuilder::FreeFactory, "MountRefusalPage"},
    {PageId::HdSettingsGroup,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Settings,
     OsdTree::Hd},
    {PageId::HdValueSheet,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Setting,
     OsdTree::Hd},
    {PageId::HdStructuredValue,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Setting,
     OsdTree::Hd},
    {PageId::HdBackgroundSheet,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::None,
     OsdTree::Hd},
    {PageId::HdStatus, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdStatusPane, PageBuilder::MakePage, "HdListPage", PageArg::Kind::Pane, OsdTree::Hd},
    {PageId::HdDateTime, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdTimeZonePick, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdServices, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdTrial, PageBuilder::MakePage, "HdListPage", PageArg::Kind::Setting, OsdTree::Hd},
    {PageId::HdSettingsProfile,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::None,
     OsdTree::Hd},
    {PageId::Rescue, PageBuilder::FreeFactory, "RescuePage"},
    {PageId::HdCheats, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdDips, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdConfigSlots,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::SlotsMode,
     OsdTree::Hd},
    {PageId::HdVideoProc, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdTableSettings,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Submenu,
     OsdTree::Hd},
    {PageId::HdStateSlots,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::SlotsMode,
     OsdTree::Hd},
    {PageId::HdChoiceList, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdControllerDevices,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::None,
     OsdTree::Hd},
    {PageId::HdControllerDevice,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::Device,
     OsdTree::Hd},
    {PageId::HdControllerPlayers,
     PageBuilder::MakePage,
     "HdListPage",
     PageArg::Kind::None,
     OsdTree::Hd},
    {PageId::HdInputTester,
     PageBuilder::MakePage,
     "HdInputTesterPage",
     PageArg::Kind::Device,
     OsdTree::Hd},
    {PageId::HdDefineWizard,
     PageBuilder::MakePage,
     "HdDefineWizardPage",
     PageArg::Kind::Device,
     OsdTree::Hd},
    {PageId::HdReader, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::HdScriptPane, PageBuilder::MakePage, "HdListPage", PageArg::Kind::None, OsdTree::Hd},
    {PageId::ButtonRemap, PageBuilder::MakePage, "ButtonRemapPage"},
    {PageId::UsbWait,
     PageBuilder::FreeFactory,
     "UsbWaitPage",
     PageArg::Kind::None,
     OsdTree::Shared},
    {PageId::ChoiceList, PageBuilder::MakePage, "ChoiceListPage"},
    {PageId::IniList, PageBuilder::MakePage, "IniListPage"},
    {PageId::Mt32Usb, PageBuilder::MakePage, "Mt32UsbPage"},
    {PageId::StorageCheck,
     PageBuilder::MakePage,
     "StorageCheckPage",
     PageArg::Kind::None,
     OsdTree::Shared},
}};

[[nodiscard]] constexpr PageArg::Kind page_takes(PageId id) noexcept {
    return infra::ordinal(id) < kPageHome.size() ? kPageHome[infra::ordinal(id)].takes
                                                 : PageArg::Kind::None;
}

[[nodiscard]] constexpr OsdTree tree_of(PageId id) noexcept {
    return infra::ordinal(id) < kPageHome.size() ? kPageHome[infra::ordinal(id)].tree
                                                 : OsdTree::Classic;
}

consteval bool page_homes_are_indexed_by_id() {
    for (std::size_t i = 0; i < kPageHome.size(); ++i) {
        if (static_cast<std::size_t>(kPageHome[i].id) != i)
            return false;
    }
    return true;
}

static_assert(
    page_homes_are_indexed_by_id(),
    "kPageHome is indexed by PageId: a row out of place is a page with the wrong home"
);

consteval bool owner_present_iff_built() {
    for (const PageHome& row : kPageHome) {
        if (row.owner.has_value() != (row.builder != PageBuilder::None))
            return false;
    }
    return true;
}

static_assert(
    owner_present_iff_built(),
    "a page has an owner class exactly when something builds it"
);

consteval bool arguments_need_make_page() {
    for (const PageHome& row : kPageHome) {
        if (row.takes != PageArg::Kind::None && row.builder != PageBuilder::MakePage)
            return false;
    }
    return true;
}

static_assert(arguments_need_make_page(), "a page that reads an argument is built by make_page");
static_assert(
    kPageHome.size() == static_cast<std::size_t>(PageId::kCount),
    "kPageHome has one row per PageId value; the closed sentinel has none"
);

}
