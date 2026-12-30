// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/ui_page_kind.h"
#include "ui/page_id.h"

namespace mister::ui {

[[nodiscard]] constexpr app::UiPageKind kind_of(PageId page) noexcept {
    using K = app::UiPageKind;
    switch (page) {
        case PageId::None:
            return K::None;
        case PageId::HdMenu:
        case PageId::CoreOptions:
        case PageId::Common:
            return K::Main;
        case PageId::System:
        case PageId::Misc:
        case PageId::StorageCheck:
            return K::System;
        case PageId::CoreSettings:
        case PageId::HdCoreSettings:
        case PageId::ArcadeDip:
        case PageId::HdDips:
        case PageId::ConfigSlots:
        case PageId::HdConfigSlots:
            return K::CoreSettings;
        case PageId::Browser:
            return K::FileBrowser;
        case PageId::Recents:
        case PageId::HdRecentGames:
            return K::Recents;
        case PageId::Cheats:
        case PageId::HdCheats:
            return K::Cheats;
        case PageId::HdSettings:
        case PageId::HdSettingsGroup:
        case PageId::HdDisplay:
        case PageId::HdValueSheet:
        case PageId::HdStructuredValue:
        case PageId::HdSettingsProfile:
        case PageId::HdBackgroundSheet:
        case PageId::HdDateTime:
        case PageId::HdTimeZonePick:
        case PageId::HdServices:
        case PageId::Network:
        case PageId::WifiNetworks:
        case PageId::WifiSaved:
        case PageId::WifiAdvanced:
        case PageId::CountryPick:
        case PageId::Bluetooth:
        case PageId::BtPair:
        case PageId::BtDevices:
            return K::Settings;
        case PageId::JoyMap:
        case PageId::KbdMap:
        case PageId::LightGunCal:
        case PageId::AdvancedMapList:
        case PageId::AdvancedMapEdit:
        case PageId::AdvancedMapButtons:
        case PageId::AdvancedMapCapture:
        case PageId::HdControllers:
        case PageId::HdControllerDevices:
        case PageId::HdControllerDevice:
        case PageId::HdControllerPlayers:
        case PageId::HdInputTester:
        case PageId::HdDefineWizard:
        case PageId::ButtonRemap:
            return K::InputSetup;
        case PageId::Info:
        case PageId::Progress:
        case PageId::MountRefusal:
        case PageId::UsbWait:
            return K::Info;
        case PageId::Confirm:
        case PageId::HdTrial:
            return K::Confirm;
        case PageId::FbTerminal:
        case PageId::ScriptRun:
        case PageId::HdScriptPane:
            return K::Console;
        case PageId::Unlock:
        case PageId::SelectIni:
        case PageId::About:
        case PageId::VideoProc:
        case PageId::Uart:
        case PageId::UartMode:
        case PageId::UartBaud:
        case PageId::Mt32Pi:
        case PageId::HdCoreAbout:
        case PageId::HdAbout:
        case PageId::HdMedia:
        case PageId::HdSlotSheet:
        case PageId::TextEntry:
        case PageId::Indicators:
        case PageId::HdStatus:
        case PageId::HdStatusPane:
        case PageId::Rescue:
        case PageId::HdVideoProc:
        case PageId::HdTableSettings:
        case PageId::HdStateSlots:
        case PageId::HdChoiceList:
        case PageId::ChoiceList:
        case PageId::IniList:
        case PageId::Mt32Usb:
        case PageId::HdReader:
        case PageId::kCount:
            break;
    }
    return K::Other;
}

}
