// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "app/page_label.h"
#include "infra/message_sum.h"
#include "proto/types.h"
#include "ui/types.h"

namespace mister::ui {

enum class PageId : std::uint8_t {
    None = 0,

    Info,
    Progress,
    Confirm,
    Unlock,
    SelectIni,
    Browser,
    Recents,
    Cheats,
    About,

    System,
    Common,
    Misc,
    VideoProc,
    Uart,
    UartMode,
    UartBaud,
    ScriptRun,
    FbTerminal,

    CoreOptions,
    ArcadeDip,

    CoreSettings,
    ConfigSlots,

    JoyMap,
    KbdMap,
    LightGunCal,
    AdvancedMapList,
    AdvancedMapEdit,
    AdvancedMapButtons,
    AdvancedMapCapture,

    Mt32Pi,

    HdMenu,
    HdCoreSettings,
    HdCoreAbout,
    HdSettings,
    HdControllers,
    HdDisplay,
    HdAbout,
    HdMedia,
    HdSlotSheet,
    HdRecentGames,

    TextEntry,
    Network,
    WifiNetworks,
    WifiSaved,
    WifiAdvanced,
    CountryPick,
    Bluetooth,
    BtPair,
    BtDevices,

    Indicators,

    MountRefusal,

    HdSettingsGroup,
    HdValueSheet,
    HdStructuredValue,

    HdBackgroundSheet,

    HdStatus,
    HdStatusPane,
    HdDateTime,
    HdTimeZonePick,
    HdServices,

    HdTrial,
    HdSettingsProfile,
    Rescue,

    HdCheats,
    HdDips,
    HdConfigSlots,
    HdVideoProc,
    HdTableSettings,
    HdStateSlots,
    HdChoiceList,

    HdControllerDevices,
    HdControllerDevice,
    HdControllerPlayers,
    HdInputTester,
    HdDefineWizard,

    HdReader,
    HdScriptPane,

    ButtonRemap,

    UsbWait,

    ChoiceList,

    IniList,

    Mt32Usb,

    StorageCheck,

    kCount,
};

template <class E>
    requires std::is_enum_v<E>
[[nodiscard]] constexpr RowKey push_row_key(PageId page, E within) noexcept {
    constexpr unsigned kPageShift = 8;
    constexpr std::size_t kWithinMask = (std::size_t{1} << kPageShift) - 1;
    const std::size_t at = (infra::ordinal(page) << kPageShift)
        | (infra::ordinal(within) & kWithinMask);
    return RowKey::in_space(RowKeySpace::Push, RowKey::Ordinal{static_cast<std::uint16_t>(at)});
}

[[nodiscard]] constexpr RowKey push_row_key(PageId page) noexcept {
    return push_row_key(page, PageId::None);
}

[[nodiscard]] constexpr app::PageLabel label_of(PageId page) noexcept {
    return app::PageLabel{std::to_underlying(page)};
}

static_assert(label_of(PageId::None) == app::PageLabel{}, "the closed OSD is the default label");

static_assert(
    static_cast<unsigned>(PageId::kCount) == 84,
    "33 stock pages, fifty with no stock state, and the closed sentinel. "
    "This pins the CARDINALITY only; the map itself — every ordinal, "
    "every New home — is joined by a check."
);

}
