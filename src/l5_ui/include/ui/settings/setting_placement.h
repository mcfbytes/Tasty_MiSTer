// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

#include "app/hd/icon_id.h"
#include "infra/message_sum.h"
#include "svc/config/setting_id.h"

namespace mister::ui {

enum class SettingTier : std::uint8_t { Everyday, More, Expert };

enum class SettingWidget : std::uint8_t {
    NoRow,
    Toggle,
    Choice,
    Stepper,
    DecimalStepper,
    Pair,
    Structured,
    ListEditor,
    DevicePick,
    SequenceCapture,
    FilePick,
    CorePick,
    TextEntry,
};

struct SettingPlacement {
    svc::SettingId id = svc::SettingId::kCount;
    SettingTier tier = SettingTier::More;
    SettingWidget widget = SettingWidget::NoRow;
    app::hd::IconId icon = app::hd::IconId::None;

    svc::SettingId shares_row_with = svc::SettingId::kCount;

    svc::SettingId successor = svc::SettingId::kCount;
};

namespace placement_rows {
using K = svc::SettingId;
using T = SettingTier;
using Wd = SettingWidget;

inline constexpr std::array<SettingPlacement, svc::kSettingCount> kSettingPlacements{{
    {.id = K::Ypbpr, .widget = Wd::NoRow, .successor = K::VgaMode},
    {.id = K::CompositeSync, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::ForcedScandoubler, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::VgaScaler, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::VgaSog, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::KeyrahMode, .tier = T::Expert, .widget = Wd::DevicePick},
    {.id = K::ResetCombo, .tier = T::More, .widget = Wd::Choice},
    {.id = K::KeyMenuAsRgui, .tier = T::Expert, .widget = Wd::Toggle},
    {.id = K::VideoMode, .tier = T::Everyday, .widget = Wd::Structured},
    {.id = K::VideoModePal, .tier = T::More, .widget = Wd::Structured},
    {.id = K::VideoModeNtsc, .tier = T::More, .widget = Wd::Structured},
    {.id = K::VideoInfo, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::VsyncAdjust, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdmiAudio96k, .tier = T::More, .widget = Wd::Choice},
    {.id = K::DviMode, .tier = T::More, .widget = Wd::Choice},
    {.id = K::HdmiLimited, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdmiCec, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::HdmiCecSleep, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::HdmiCecWake, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::HdmiCecInputMode, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdmiCecPowerOn, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::HdmiCecClock, .tier = T::Expert, .widget = Wd::DecimalStepper},
    {.id = K::KbdNomouse, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::MouseThrottle, .tier = T::Everyday, .widget = Wd::Stepper},
    {.id = K::Bootscreen, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::VscaleMode, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::VscaleBorder, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::RbfHideDatecode, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::MenuPal, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::Bootcore, .tier = T::Everyday, .widget = Wd::CorePick},
    {.id = K::BootcoreTimeout, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::Font, .tier = T::Expert, .widget = Wd::FilePick},
    {.id = K::FbSize, .tier = T::Expert, .widget = Wd::Choice},
    {.id = K::FbTerminal, .tier = T::More, .widget = Wd::Choice},
    {.id = K::OsdTimeout, .tier = T::Everyday, .widget = Wd::Stepper},
    {.id = K::DirectVideo, .tier = T::Expert, .widget = Wd::Choice},
    {.id = K::OsdRotate, .tier = T::More, .widget = Wd::Choice},
    {.id = K::Deadzone, .tier = T::Everyday, .widget = Wd::ListEditor},
    {.id = K::GamepadDefaults, .tier = T::More, .widget = Wd::Choice},
    {.id = K::Recents, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::ControllerInfo, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::RefreshMin, .tier = T::More, .widget = Wd::DecimalStepper},
    {.id = K::RefreshMax, .tier = T::More, .widget = Wd::DecimalStepper},
    {.id = K::JammaVid, .tier = T::Expert, .widget = Wd::DevicePick},
    {.id = K::JammaPid,
     .tier = T::Expert,
     .widget = Wd::DevicePick,
     .shares_row_with = K::JammaVid},
    {.id = K::Jamma2Vid, .tier = T::Expert, .widget = Wd::DevicePick},
    {.id = K::Jamma2Pid,
     .tier = T::Expert,
     .widget = Wd::DevicePick,
     .shares_row_with = K::Jamma2Vid},
    {.id = K::SniperMode, .tier = T::More, .widget = Wd::Choice},
    {.id = K::BrowseExpand, .tier = T::Expert, .widget = Wd::Toggle},
    {.id = K::Logo, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::SharedFolder, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::NoMergeVid, .tier = T::More, .widget = Wd::DevicePick},
    {.id = K::NoMergePid,
     .tier = T::More,
     .widget = Wd::DevicePick,
     .shares_row_with = K::NoMergeVid},
    {.id = K::NoMergeVidpid, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::CustomAspectRatio1, .tier = T::More, .widget = Wd::Pair},
    {.id = K::CustomAspectRatio2, .tier = T::More, .widget = Wd::Pair},
    {.id = K::SpinnerVid, .tier = T::More, .widget = Wd::DevicePick},
    {.id = K::SpinnerPid,
     .tier = T::More,
     .widget = Wd::DevicePick,
     .shares_row_with = K::SpinnerVid},
    {.id = K::SpinnerAxis, .tier = T::More, .widget = Wd::Choice},
    {.id = K::SpinnerThrottle, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::AfilterDefault, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::VfilterDefault, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::VfilterVerticalDefault, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::VfilterScanlinesDefault, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::ShmaskDefault, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::ShmaskModeDefault, .tier = T::More, .widget = Wd::Choice},
    {.id = K::PresetDefault, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::LogFileEntry, .tier = T::Expert, .widget = Wd::Toggle},
    {.id = K::BtAutoDisconnect, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::BtResetBeforePair, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::Waitmount, .tier = T::Expert, .widget = Wd::TextEntry},
    {.id = K::Rumble, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::WheelForce, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::WheelRange, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::HdmiGameMode, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::VrrMode, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::VrrVesaFramerate, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::VideoOff, .tier = T::Everyday, .widget = Wd::Stepper},
    {.id = K::VideoOffLogo, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::Player1Controller, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::Player2Controller, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::Player3Controller, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::Player4Controller, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::Player5Controller, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::Player6Controller, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::DisableAutofire, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::VideoBrightness, .tier = T::Everyday, .widget = Wd::Stepper},
    {.id = K::VideoContrast, .tier = T::Everyday, .widget = Wd::Stepper},
    {.id = K::VideoSaturation, .tier = T::Everyday, .widget = Wd::Stepper},
    {.id = K::VideoHue, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::VideoGainOffset, .tier = T::Expert, .widget = Wd::Structured},
    {.id = K::Hdr, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdrMaxNits, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::HdrAvgNits, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::VgaMode, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::NtscMode, .tier = T::More, .widget = Wd::Choice},
    {.id = K::ControllerUniqueMapping, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::OsdLock, .tier = T::More, .widget = Wd::SequenceCapture},
    {.id = K::OsdLockTime, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::Debug, .tier = T::Expert, .widget = Wd::Choice},
    {.id = K::Lookahead, .tier = T::Expert, .widget = Wd::Choice},
    {.id = K::Main, .tier = T::Expert, .widget = Wd::FilePick},
    {.id = K::VfilterInterlaceDefault, .tier = T::More, .widget = Wd::FilePick},
    {.id = K::AutofireRates, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::AutofireOnDirections, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::ScreenshotImageFormat, .tier = T::More, .widget = Wd::Choice},
    {.id = K::Xbe2Shift, .tier = T::Expert, .widget = Wd::SequenceCapture},
    {.id = K::SpdQuirk, .tier = T::Expert, .widget = Wd::Choice},
    {.id = K::HdmiOff, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::KeyboardAsJoystick, .tier = T::More, .widget = Wd::ListEditor},
    {.id = K::SanityCheck, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::ScanrateLock, .tier = T::Expert, .widget = Wd::Toggle},
    {.id = K::OsdStyle, .tier = T::Expert, .widget = Wd::Toggle},
    {.id = K::HdOsdFps, .tier = T::Expert, .widget = Wd::Stepper},
    {.id = K::HdTheme, .widget = Wd::NoRow, .successor = K::HdLayout},
    {.id = K::HdLayout, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdColors, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdGameDisplay, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdMenuOpacity, .tier = T::Everyday, .widget = Wd::Stepper},
    {.id = K::Autosave, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::AutosaveInfo, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::HdStreamPrivacy, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::MenuSwapConfirm, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::HdTextSize, .tier = T::Everyday, .widget = Wd::Choice},
    {.id = K::HdHighContrast, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::HdReduceTransparency, .tier = T::Everyday, .widget = Wd::Toggle},
    {.id = K::Api, .tier = T::Expert, .widget = Wd::Toggle},
    {.id = K::ScreenshotInfo, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::RememberLastCore, .tier = T::More, .widget = Wd::Toggle},
    {.id = K::DpadThreshold, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::AutosaveBackups, .tier = T::More, .widget = Wd::Stepper},
    {.id = K::VsyncAdjustMethod, .tier = T::Everyday, .widget = Wd::Choice},
}};
}

using placement_rows::kSettingPlacements;

[[nodiscard]] constexpr const SettingPlacement& placement_of(svc::SettingId id) noexcept {
    return kSettingPlacements[infra::ordinal(id)];
}

}
