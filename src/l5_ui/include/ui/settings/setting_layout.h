// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "app/hd/icon_id.h"
#include "svc/config/setting_id.h"
#include "ui/page_id.h"
#include "ui/settings/setting_group.h"
#include "ui/status_pane.h"

namespace mister::ui {

enum class SettingVerb : std::uint8_t {
    Scripts,
    Reboot,
    StorageDevice,
    ReloadCore,
    RestartMenu,
    ReturnToMenu,
    BootSwitches,
    LockNow,
    HelpDocs,
    SystemReport,
    LinuxConsole,
    CheckStorage,
    kCount,
};

enum class StatusSetting : std::uint8_t {
    FrontEndBackground,
    Volume,
    Mute,
    CoreVolume,
    CoreAudioFilter,
    kCount,
};

enum class RowGate : std::uint8_t {
    Always,
    InGame,
};

struct SettingLayoutRow {
    enum class Kind : std::uint8_t { Key, Group, Page, Verb, Status, View, Header, Separator };

    SettingGroup group = SettingGroup::kCount;
    Kind kind = Kind::Separator;
    svc::SettingId key = svc::SettingId::kCount;
    SettingGroup sub = SettingGroup::kCount;
    PageId page = PageId::None;
    SettingVerb verb = SettingVerb::kCount;
    StatusSetting status = StatusSetting::kCount;
    StatusPane pane = StatusPane::kCount;
    std::string_view label{};
    app::hd::IconId icon = app::hd::IconId::None;
    RowGate gate = RowGate::Always;

    [[nodiscard]] constexpr SettingLayoutRow in_game() const noexcept {
        SettingLayoutRow row = *this;
        row.gate = RowGate::InGame;
        return row;
    }

    [[nodiscard]] static constexpr SettingLayoutRow of_key(
        SettingGroup g,
        svc::SettingId id
    ) noexcept {
        return SettingLayoutRow{.group = g, .kind = Kind::Key, .key = id};
    }

    struct Nesting {
        SettingGroup parent = SettingGroup::kCount;
        SettingGroup child = SettingGroup::kCount;
    };

    [[nodiscard]] static constexpr SettingLayoutRow of_group(Nesting n) noexcept {
        return SettingLayoutRow{.group = n.parent, .kind = Kind::Group, .sub = n.child};
    }

    [[nodiscard]] static constexpr SettingLayoutRow of_page(
        SettingGroup g,
        PageId page,
        std::string_view label,
        app::hd::IconId icon
    ) noexcept {
        return SettingLayoutRow{
            .group = g,
            .kind = Kind::Page,
            .page = page,
            .label = label,
            .icon = icon
        };
    }

    [[nodiscard]] static constexpr SettingLayoutRow of_verb(
        SettingGroup g,
        SettingVerb verb,
        std::string_view label
    ) noexcept {
        return SettingLayoutRow{.group = g, .kind = Kind::Verb, .verb = verb, .label = label};
    }

    [[nodiscard]] static constexpr SettingLayoutRow of_status(
        SettingGroup g,
        StatusSetting status
    ) noexcept {
        return SettingLayoutRow{.group = g, .kind = Kind::Status, .status = status};
    }

    [[nodiscard]] static constexpr SettingLayoutRow of_view(
        SettingGroup g,
        StatusPane pane,
        std::string_view label
    ) noexcept {
        return SettingLayoutRow{.group = g, .kind = Kind::View, .pane = pane, .label = label};
    }

    [[nodiscard]] static constexpr SettingLayoutRow header(
        SettingGroup g,
        std::string_view label
    ) noexcept {
        return SettingLayoutRow{.group = g, .kind = Kind::Header, .label = label};
    }

    [[nodiscard]] static constexpr SettingLayoutRow separator(SettingGroup g) noexcept {
        return SettingLayoutRow{.group = g, .kind = Kind::Separator};
    }
};

namespace layout_rows {
using G = SettingGroup;
using K = svc::SettingId;
using R = SettingLayoutRow;
using app::hd::IconId;

inline constexpr auto kSettingLayout = std::to_array<SettingLayoutRow>({
    R::of_group({.parent = G::Hub, .child = G::Picture}),
    R::of_group({.parent = G::Hub, .child = G::Sound}),
    R::of_group({.parent = G::Hub, .child = G::Controllers}),
    R::of_group({.parent = G::Hub, .child = G::Network}),
    R::of_group({.parent = G::Hub, .child = G::Storage}),
    R::of_group({.parent = G::Hub, .child = G::MenuStartup}),
    R::of_group({.parent = G::Hub, .child = G::System}),
    R::of_page(G::Hub, PageId::HdStatus, "Status", IconId::Status),
    R::separator(G::Hub),
    R::of_group({.parent = G::Hub, .child = G::Find}),
    R::of_group({.parent = G::Hub, .child = G::Changed}),

    R::of_key(G::Picture, K::VideoMode),
    R::of_key(G::Picture, K::VsyncAdjust),
    R::of_key(G::Picture, K::VsyncAdjustMethod),
    R::of_key(G::Picture, K::VrrMode),
    R::of_key(G::Picture, K::VscaleMode),
    R::of_key(G::Picture, K::Hdr),
    R::of_key(G::Picture, K::HdmiLimited),
    R::of_group({.parent = G::Picture, .child = G::PictureColour}),
    R::of_group({.parent = G::Picture, .child = G::PictureFilters}),
    R::of_group({.parent = G::Picture, .child = G::PictureAnalog}),
    R::of_group({.parent = G::Picture, .child = G::PictureMore}),

    R::of_key(G::PictureColour, K::VideoBrightness),
    R::of_key(G::PictureColour, K::VideoContrast),
    R::of_key(G::PictureColour, K::VideoSaturation),
    R::of_key(G::PictureColour, K::VideoHue),
    R::of_key(G::PictureColour, K::VideoGainOffset),

    R::of_page(G::PictureFilters, PageId::HdVideoProc, "Video processing", IconId::Picture)
        .in_game(),
    R::of_key(G::PictureFilters, K::VfilterDefault),
    R::of_key(G::PictureFilters, K::VfilterVerticalDefault),
    R::of_key(G::PictureFilters, K::VfilterScanlinesDefault),
    R::of_key(G::PictureFilters, K::VfilterInterlaceDefault),
    R::of_key(G::PictureFilters, K::ShmaskDefault),
    R::of_key(G::PictureFilters, K::ShmaskModeDefault),
    R::of_key(G::PictureFilters, K::PresetDefault),

    R::of_key(G::PictureAnalog, K::VgaMode),
    R::of_key(G::PictureAnalog, K::CompositeSync),
    R::of_key(G::PictureAnalog, K::ForcedScandoubler),
    R::of_key(G::PictureAnalog, K::VgaScaler),
    R::of_key(G::PictureAnalog, K::VgaSog),
    R::of_key(G::PictureAnalog, K::NtscMode),

    R::header(G::PictureMore, "Resolution"),
    R::of_key(G::PictureMore, K::VideoModePal),
    R::of_key(G::PictureMore, K::VideoModeNtsc),
    R::header(G::PictureMore, "Refresh"),
    R::of_key(G::PictureMore, K::RefreshMin),
    R::of_key(G::PictureMore, K::RefreshMax),
    R::of_key(G::PictureMore, K::VrrVesaFramerate),
    R::of_key(G::PictureMore, K::ScanrateLock),
    R::header(G::PictureMore, "Scaling"),
    R::of_key(G::PictureMore, K::VscaleBorder),
    R::of_key(G::PictureMore, K::CustomAspectRatio1),
    R::of_key(G::PictureMore, K::CustomAspectRatio2),
    R::header(G::PictureMore, "HDR"),
    R::of_key(G::PictureMore, K::HdrMaxNits),
    R::of_key(G::PictureMore, K::HdrAvgNits),
    R::header(G::PictureMore, "HDMI"),
    R::of_key(G::PictureMore, K::DviMode),
    R::of_key(G::PictureMore, K::HdmiGameMode),
    R::of_key(G::PictureMore, K::SpdQuirk),
    R::of_key(G::PictureMore, K::DirectVideo),
    R::of_group({.parent = G::PictureMore, .child = G::PictureCec}),

    R::of_key(G::PictureCec, K::HdmiCec),
    R::of_key(G::PictureCec, K::HdmiCecInputMode),
    R::of_key(G::PictureCec, K::HdmiCecPowerOn),
    R::of_key(G::PictureCec, K::HdmiCecSleep),
    R::of_key(G::PictureCec, K::HdmiCecWake),
    R::of_key(G::PictureCec, K::HdmiCecClock),

    R::of_view(G::Sound, StatusPane::Sound, "Output"),
    R::of_status(G::Sound, StatusSetting::Volume),
    R::of_status(G::Sound, StatusSetting::Mute),
    R::of_status(G::Sound, StatusSetting::CoreVolume).in_game(),
    R::of_status(G::Sound, StatusSetting::CoreAudioFilter).in_game(),
    R::of_key(G::Sound, K::HdmiAudio96k),
    R::of_key(G::Sound, K::AfilterDefault),

    R::of_group({.parent = G::Controllers, .child = G::ControllersDevices}),
    R::of_group({.parent = G::Controllers, .child = G::ControllersPlayers}),
    R::of_page(G::Controllers, PageId::BtPair, "Pair a controller", IconId::Bluetooth),
    R::of_page(G::Controllers, PageId::JoyMap, "Define buttons", IconId::None),
    R::of_page(G::Controllers, PageId::KbdMap, "Remap keyboard", IconId::None),
    R::of_page(G::Controllers, PageId::AdvancedMapList, "Advanced rules", IconId::None),
    R::of_key(G::Controllers, K::Rumble),
    R::of_key(G::Controllers, K::MenuSwapConfirm),
    R::of_group({.parent = G::Controllers, .child = G::ControllersBluetooth}),
    R::of_group({.parent = G::Controllers, .child = G::ControllersAutofire}),
    R::of_group({.parent = G::Controllers, .child = G::ControllersPointer}),
    R::of_group({.parent = G::Controllers, .child = G::ControllersMore}),

    R::of_key(G::ControllersDevices, K::Deadzone),
    R::of_key(G::ControllersDevices, K::DpadThreshold),
    R::of_key(G::ControllersDevices, K::NoMergeVidpid),
    R::of_key(G::ControllersDevices, K::NoMergeVid),
    R::of_key(G::ControllersDevices, K::ControllerUniqueMapping),
    R::of_key(G::ControllersDevices, K::SpinnerVid),
    R::of_key(G::ControllersDevices, K::KeyboardAsJoystick),
    R::of_key(G::ControllersDevices, K::WheelForce),
    R::of_key(G::ControllersDevices, K::WheelRange),

    R::of_key(G::ControllersPlayers, K::Player1Controller),
    R::of_key(G::ControllersPlayers, K::Player2Controller),
    R::of_key(G::ControllersPlayers, K::Player3Controller),
    R::of_key(G::ControllersPlayers, K::Player4Controller),
    R::of_key(G::ControllersPlayers, K::Player5Controller),
    R::of_key(G::ControllersPlayers, K::Player6Controller),

    R::of_key(G::ControllersBluetooth, K::BtAutoDisconnect),
    R::of_key(G::ControllersBluetooth, K::BtResetBeforePair),

    R::of_key(G::ControllersAutofire, K::DisableAutofire),
    R::of_key(G::ControllersAutofire, K::AutofireRates),
    R::of_key(G::ControllersAutofire, K::AutofireOnDirections),

    R::of_key(G::ControllersPointer, K::MouseThrottle),
    R::of_key(G::ControllersPointer, K::KbdNomouse),
    R::of_key(G::ControllersPointer, K::SniperMode),
    R::of_key(G::ControllersPointer, K::SpinnerAxis),
    R::of_key(G::ControllersPointer, K::SpinnerThrottle),
    R::of_page(G::ControllersPointer, PageId::LightGunCal, "Light gun calibration", IconId::None),

    R::of_key(G::ControllersMore, K::GamepadDefaults),
    R::of_key(G::ControllersMore, K::ResetCombo),
    R::of_key(G::ControllersMore, K::ControllerInfo),
    R::of_key(G::ControllersMore, K::JammaVid),
    R::of_key(G::ControllersMore, K::Jamma2Vid),
    R::of_key(G::ControllersMore, K::KeyrahMode),
    R::of_key(G::ControllersMore, K::KeyMenuAsRgui),
    R::of_key(G::ControllersMore, K::Xbe2Shift),

    R::of_key(G::Network, K::HdStreamPrivacy),

    R::of_view(G::Storage, StatusPane::Drives, "Drives"),
    R::of_verb(G::Storage, SettingVerb::StorageDevice, "Storage device"),
    R::of_verb(G::Storage, SettingVerb::CheckStorage, "Check storage"),
    R::of_key(G::Storage, K::Autosave),
    R::of_key(G::Storage, K::Recents),
    R::of_key(G::Storage, K::AutosaveBackups),
    R::of_key(G::Storage, K::AutosaveInfo),
    R::of_key(G::Storage, K::ScreenshotImageFormat),
    R::of_key(G::Storage, K::ScreenshotInfo),
    R::of_key(G::Storage, K::SharedFolder),
    R::of_key(G::Storage, K::Waitmount),

    R::of_group({.parent = G::MenuStartup, .child = G::MenuLook}),
    R::of_key(G::MenuStartup, K::Bootcore),
    R::of_key(G::MenuStartup, K::BootcoreTimeout),
    R::of_group({.parent = G::MenuStartup, .child = G::MenuIdle}),
    R::of_group({.parent = G::MenuStartup, .child = G::MenuLock}),
    R::of_key(G::MenuStartup, K::Logo),
    R::of_group({.parent = G::MenuStartup, .child = G::MenuMore}),
    R::of_group({.parent = G::MenuStartup, .child = G::MenuAnalog}),

    R::of_key(G::MenuLook, K::HdLayout),
    R::of_key(G::MenuLook, K::HdColors),
    R::of_key(G::MenuLook, K::HdGameDisplay),
    R::of_key(G::MenuLook, K::HdMenuOpacity),
    R::of_key(G::MenuLook, K::HdTextSize),
    R::of_key(G::MenuLook, K::HdHighContrast),
    R::of_key(G::MenuLook, K::HdReduceTransparency),
    R::of_status(G::MenuLook, StatusSetting::FrontEndBackground),
    R::of_key(G::MenuLook, K::HdOsdFps),
    R::of_key(G::MenuLook, K::OsdStyle),

    R::of_key(G::MenuIdle, K::OsdTimeout),
    R::of_key(G::MenuIdle, K::VideoOff),
    R::of_key(G::MenuIdle, K::VideoOffLogo),
    R::of_key(G::MenuIdle, K::HdmiOff),

    R::of_key(G::MenuLock, K::OsdLock),
    R::of_key(G::MenuLock, K::OsdLockTime),
    R::of_verb(G::MenuLock, SettingVerb::LockNow, "Lock now"),

    R::of_key(G::MenuMore, K::VideoInfo),
    R::of_key(G::MenuMore, K::RbfHideDatecode),
    R::of_key(G::MenuMore, K::MenuPal),
    R::of_key(G::MenuMore, K::Bootscreen),
    R::of_key(G::MenuMore, K::Lookahead),
    R::of_key(G::MenuMore, K::RememberLastCore),

    R::of_key(G::MenuAnalog, K::OsdRotate),
    R::of_key(G::MenuAnalog, K::Font),
    R::of_key(G::MenuAnalog, K::BrowseExpand),

    R::of_page(G::System, PageId::HdDateTime, "Date & time", IconId::Clock),
    R::of_page(G::System, PageId::HdSettingsProfile, "Settings profile", IconId::None),
    R::of_verb(G::System, SettingVerb::Scripts, "Scripts"),
    R::of_verb(G::System, SettingVerb::HelpDocs, "Help & manuals"),
    R::of_group({.parent = G::System, .child = G::SystemAlphabetical}),
    R::of_group({.parent = G::System, .child = G::SystemDeveloper}),
    R::of_verb(G::System, SettingVerb::SystemReport, "Save system report"),
    R::of_page(G::System, PageId::HdAbout, "About", IconId::None),
    R::of_group({.parent = G::System, .child = G::SystemRestart}),

    R::of_key(G::SystemDeveloper, K::SanityCheck),
    R::of_key(G::SystemDeveloper, K::FbTerminal),
    R::of_key(G::SystemDeveloper, K::Debug),
    R::of_key(G::SystemDeveloper, K::LogFileEntry),
    R::of_key(G::SystemDeveloper, K::Api),
    R::of_key(G::SystemDeveloper, K::FbSize),
    R::of_view(G::SystemDeveloper, StatusPane::LinkHealth, "Link health"),
    R::of_view(G::SystemDeveloper, StatusPane::MenuRenderer, "Menu renderer"),
    R::of_group({.parent = G::SystemDeveloper, .child = G::SystemUnwired}),
    R::of_verb(G::SystemDeveloper, SettingVerb::BootSwitches, "Boot switches"),
    R::of_verb(G::SystemDeveloper, SettingVerb::LinuxConsole, "Open the Linux console"),

    R::of_verb(G::SystemRestart, SettingVerb::ReloadCore, "Reload core"),
    R::of_verb(G::SystemRestart, SettingVerb::RestartMenu, "Restart menu"),
    R::of_verb(G::SystemRestart, SettingVerb::Reboot, "Reboot"),
    R::of_verb(G::SystemRestart, SettingVerb::ReturnToMenu, "Return to main menu"),

    R::of_key(G::CoreOverrides, K::Main),
});
}

using layout_rows::kSettingLayout;

}
