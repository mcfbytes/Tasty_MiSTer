// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <span>
#include <type_traits>
#include <variant>

#include "infra/indexed_array.h"
#include "infra/message_sum.h"
#include "svc/config.h"
#include "svc/config/field_ref.h"
#include "svc/config/setting_id.h"
#include "svc/config_snapshot.h"

namespace mister::svc::detail {

struct RowId {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr RowId classic(std::size_t j) noexcept {
        return RowId{static_cast<std::uint16_t>(j)};
    }

    [[nodiscard]] static constexpr RowId extension(std::size_t j) noexcept {
        return RowId{static_cast<std::uint16_t>(kNumIniOptions + j)};
    }

    friend constexpr bool operator==(RowId, RowId) = default;
};

[[nodiscard]] constexpr SettingId setting_of(RowId row) noexcept {
    return static_cast<SettingId>(row.v);
}

[[nodiscard]] constexpr RowId row_of(SettingId id) noexcept {
    return RowId{static_cast<std::uint16_t>(infra::ordinal(id))};
}

constexpr std::int64_t kU32Max = std::numeric_limits<std::uint32_t>::max();
constexpr std::int64_t kU16Max = 0xFFFF;

inline constexpr Option kSchema[] = {

    {"YPBPR", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"COMPOSITE_SYNC", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"FORCED_SCANDOUBLER", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"VGA_SCALER", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"VGA_SOG", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"KEYRAH_MODE", OptionType::Hex32, OptionShape::Int{0, kU32Max, 0}, 0, false},
    {"RESET_COMBO", OptionType::U8, OptionShape::Int{0, 3, 0}, 0, false},
    {"KEY_MENU_AS_RGUI", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"VIDEO_MODE", OptionType::Str, OptionShape::Str{1023}, 1024, false},
    {"VIDEO_MODE_PAL", OptionType::Str, OptionShape::Str{1023}, 1024, false},
    {"VIDEO_MODE_NTSC", OptionType::Str, OptionShape::Str{1023}, 1024, false},
    {"VIDEO_INFO", OptionType::U8, OptionShape::Int{0, 10, 0}, 0, false},
    {"VSYNC_ADJUST", OptionType::U8, OptionShape::Int{0, 2, 0}, 0, false},
    {"HDMI_AUDIO_96K", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},

    {"DVI_MODE", OptionType::U8, OptionShape::Int{0, 1, 2}, 0, true},
    {"HDMI_LIMITED", OptionType::U8, OptionShape::Int{0, 2, 0}, 0, false},
    {"HDMI_CEC", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"HDMI_CEC_SLEEP", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"HDMI_CEC_WAKE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"HDMI_CEC_INPUT_MODE", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"HDMI_CEC_POWER_ON", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"HDMI_CEC_CLOCK", OptionType::F32, OptionShape::Int{0, 100, 0}, 0, false},
    {"KBD_NOMOUSE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},

    {"MOUSE_THROTTLE", OptionType::U8, OptionShape::Int{1, 100, 0}, 0, true},
    {"BOOTSCREEN", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"VSCALE_MODE", OptionType::U8, OptionShape::Int{0, 5, 0}, 0, false},
    {"VSCALE_BORDER", OptionType::U16, OptionShape::Int{0, 399, 0}, 0, false},
    {"RBF_HIDE_DATECODE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"MENU_PAL", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"BOOTCORE", OptionType::Str, OptionShape::Str{255}, 256, false},

    {"BOOTCORE_TIMEOUT", OptionType::I16, OptionShape::Int{2, 30, 0}, 0, true},
    {"FONT", OptionType::Str, OptionShape::Str{1023}, 1024, false},
    {"FB_SIZE", OptionType::U8, OptionShape::Int{0, 4, 0}, 0, false},
    {"FB_TERMINAL", OptionType::U8, OptionShape::Int{0, 2, 1}, 0, false},
    {"OSD_TIMEOUT", OptionType::I16, OptionShape::Int{0, 3600, 0}, 0, false},
    {"DIRECT_VIDEO", OptionType::U8, OptionShape::Int{0, 2, 0}, 0, false},
    {"OSD_ROTATE", OptionType::U8, OptionShape::Int{0, 3, 0}, 0, false},
    {"DEADZONE", OptionType::StrArr, OptionShape::StrArr{32, 256}, 8192, false},
    {"GAMEPAD_DEFAULTS", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"RECENTS", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"CONTROLLER_INFO", OptionType::U8, OptionShape::Int{0, 10, 6}, 0, false},
    {"REFRESH_MIN", OptionType::F32, OptionShape::Int{0, 150, 0}, 0, false},
    {"REFRESH_MAX", OptionType::F32, OptionShape::Int{0, 150, 0}, 0, false},
    {"JAMMA_VID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"JAMMA_PID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"JAMMA2_VID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"JAMMA2_PID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"SNIPER_MODE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"BROWSE_EXPAND", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"LOGO", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"SHARED_FOLDER", OptionType::Str, OptionShape::Str{1023}, 1024, false},
    {"NO_MERGE_VID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"NO_MERGE_PID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"NO_MERGE_VIDPID", OptionType::Hex32Arr, OptionShape::Int{0, kU32Max, 0}, 1024, false},
    {"CUSTOM_ASPECT_RATIO_1", OptionType::Str, OptionShape::Str{15}, 16, false},
    {"CUSTOM_ASPECT_RATIO_2", OptionType::Str, OptionShape::Str{15}, 16, false},
    {"SPINNER_VID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"SPINNER_PID", OptionType::Hex16, OptionShape::Int{0, kU16Max, 0}, 0, false},
    {"SPINNER_AXIS", OptionType::U8, OptionShape::Int{0, 2, 0}, 0, false},
    {"SPINNER_THROTTLE", OptionType::I32, OptionShape::Int{-10000, 10000, 0}, 0, false},
    {"AFILTER_DEFAULT", OptionType::Str, OptionShape::Str{1022}, 1023, false},
    {"VFILTER_DEFAULT", OptionType::Str, OptionShape::Str{1022}, 1023, false},
    {"VFILTER_VERTICAL_DEFAULT", OptionType::Str, OptionShape::Str{1022}, 1023, false},
    {"VFILTER_SCANLINES_DEFAULT", OptionType::Str, OptionShape::Str{1022}, 1023, false},
    {"SHMASK_DEFAULT", OptionType::Str, OptionShape::Str{1022}, 1023, false},
    {"SHMASK_MODE_DEFAULT", OptionType::U8, OptionShape::Int{0, 255, 0}, 0, false},
    {"PRESET_DEFAULT", OptionType::Str, OptionShape::Str{1022}, 1023, false},
    {"LOG_FILE_ENTRY", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"BT_AUTO_DISCONNECT", OptionType::U32, OptionShape::Int{0, 180, 0}, 0, false},
    {"BT_RESET_BEFORE_PAIR", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"WAITMOUNT", OptionType::Str, OptionShape::Str{1023}, 1024, false},
    {"RUMBLE", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"WHEEL_FORCE", OptionType::U8, OptionShape::Int{0, 100, 50}, 0, false},
    {"WHEEL_RANGE", OptionType::U16, OptionShape::Int{0, 1000, 0}, 0, false},
    {"HDMI_GAME_MODE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"VRR_MODE", OptionType::U8, OptionShape::Int{0, 4, 0}, 0, false},
    {"VRR_VESA_FRAMERATE", OptionType::U8, OptionShape::Int{0, 255, 0}, 0, false},
    {"VIDEO_OFF", OptionType::I16, OptionShape::Int{0, 3600, 0}, 0, false},
    {"VIDEO_OFF_LOGO", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"PLAYER_1_CONTROLLER", OptionType::StrArr, OptionShape::StrArr{8, 256}, 2048, false},
    {"PLAYER_2_CONTROLLER", OptionType::StrArr, OptionShape::StrArr{8, 256}, 2048, false},
    {"PLAYER_3_CONTROLLER", OptionType::StrArr, OptionShape::StrArr{8, 256}, 2048, false},
    {"PLAYER_4_CONTROLLER", OptionType::StrArr, OptionShape::StrArr{8, 256}, 2048, false},
    {"PLAYER_5_CONTROLLER", OptionType::StrArr, OptionShape::StrArr{8, 256}, 2048, false},
    {"PLAYER_6_CONTROLLER", OptionType::StrArr, OptionShape::StrArr{8, 256}, 2048, false},
    {"DISABLE_AUTOFIRE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"VIDEO_BRIGHTNESS", OptionType::U8, OptionShape::Int{0, 100, 50}, 0, false},
    {"VIDEO_CONTRAST", OptionType::U8, OptionShape::Int{0, 100, 50}, 0, false},
    {"VIDEO_SATURATION", OptionType::U8, OptionShape::Int{0, 100, 100}, 0, false},
    {"VIDEO_HUE", OptionType::U16, OptionShape::Int{0, 360, 0}, 0, false},

    {"VIDEO_GAIN_OFFSET", OptionType::Str, OptionShape::Str{256}, 256, false},
    {"HDR", OptionType::U8, OptionShape::Int{0, 2, 0}, 0, false},
    {"HDR_MAX_NITS", OptionType::U16, OptionShape::Int{100, 10000, 1000}, 0, false},
    {"HDR_AVG_NITS", OptionType::U16, OptionShape::Int{100, 10000, 250}, 0, false},
    {"VGA_MODE", OptionType::Str, OptionShape::Str{15}, 16, false},
    {"NTSC_MODE", OptionType::U8, OptionShape::Int{0, 2, 0}, 0, false},
    {"CONTROLLER_UNIQUE_MAPPING", OptionType::Array, OptionShape::Int{0, kU32Max, 0}, 1024, false},
    {"OSD_LOCK", OptionType::Str, OptionShape::Str{24}, 25, false},
    {"OSD_LOCK_TIME", OptionType::U16, OptionShape::Int{0, 60, 0}, 0, false},
    {"DEBUG", OptionType::U8, OptionShape::Int{0, 2, 0}, 0, false},
    {"LOOKAHEAD", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"MAIN", OptionType::Str, OptionShape::Str{1023}, 1024, false},
    {"VFILTER_INTERLACE_DEFAULT", OptionType::Str, OptionShape::Str{1022}, 1023, false},
    {"AUTOFIRE_RATES", OptionType::Str, OptionShape::Str{3071}, 3072, false},
    {"AUTOFIRE_ON_DIRECTIONS", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"SCREENSHOT_IMAGE_FORMAT", OptionType::Str, OptionShape::Str{15}, 16, false},
    {"XBE2_SHIFT", OptionType::U16, OptionShape::Int{0, 0x22F, 0}, 0, false},
    {"SPD_QUIRK", OptionType::U8, OptionShape::Int{0, 3, 0}, 0, false},
    {"HDMI_OFF", OptionType::U16, OptionShape::Int{0, 1440, 0}, 0, false},
    {"KEYBOARD_AS_JOYSTICK", OptionType::Hex32Arr, OptionShape::Int{0, kU32Max, 0}, 1024, false},
    {"SANITY_CHECK", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
};

inline constexpr Option kExtSchema[] = {
    {"SCANRATE_LOCK", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"OSD_STYLE", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"HD_OSD_FPS", OptionType::U8, OptionShape::Int{1, 30, 10}, 0, false},
    {"HD_THEME", OptionType::U8, OptionShape::Int{0, 255, 0}, 0, false},
    {"HD_LAYOUT", OptionType::U8, OptionShape::Int{0, 255, 255}, 0, false},
    {"HD_COLORS", OptionType::U8, OptionShape::Int{0, 255, 255}, 0, false},
    {"HD_GAME_DISPLAY", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"HD_MENU_OPACITY", OptionType::U8, OptionShape::Int{50, 100, 85}, 0, false},
    {"AUTOSAVE", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"AUTOSAVE_INFO", OptionType::U8, OptionShape::Int{0, 10, 3}, 0, false},
    {"HD_STREAM_PRIVACY", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"MENU_SWAP_CONFIRM", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"HD_TEXT_SIZE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"HD_HIGH_CONTRAST", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"HD_REDUCE_TRANSPARENCY", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"API", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"SCREENSHOT_INFO", OptionType::U8, OptionShape::Int{0, 1, 1}, 0, false},
    {"REMEMBER_LAST_CORE", OptionType::U8, OptionShape::Int{0, 1, 0}, 0, false},
    {"DPAD_THRESHOLD", OptionType::U8, OptionShape::Int{5, 95, 50}, 0, false},
    {"AUTOSAVE_BACKUPS", OptionType::U8, OptionShape::Int{0, 9, 3}, 0, false},
    {"VSYNC_ADJUST_METHOD", OptionType::Str, OptionShape::Str{15}, 16, false},
};

[[nodiscard]] constexpr const Option& option_at(RowId id) noexcept {
    return (id.v < kNumIniOptions) ? kSchema[id.v] : kExtSchema[id.v - kNumIniOptions];
}

template <class Holds>
[[nodiscard]] constexpr bool every_row(Holds holds) {
    for (std::size_t j = 0; j < std::size(kSchema); ++j) {
        if (!holds(RowId::classic(j)))
            return false;
    }
    for (std::size_t j = 0; j < std::size(kExtSchema); ++j) {
        if (!holds(RowId::extension(j)))
            return false;
    }
    return true;
}

template <class Values>
[[nodiscard]] constexpr auto field_of(Values& v, SettingId id) noexcept {
    constexpr bool kRead = std::is_const_v<Values>;
    using Ref = std::conditional_t<kRead, FieldView, FieldRef>;
    using Text = std::conditional_t<kRead, std::span<const char>, std::span<char>>;
    using Slots = std::conditional_t<kRead, std::span<const char[256]>, std::span<char[256]>>;
    using List = std::
        conditional_t<kRead, std::span<const std::uint32_t, 256>, std::span<std::uint32_t, 256>>;
    switch (id) {
        case SettingId::Ypbpr:
            return Ref{&v.vga_mode_int};
        case SettingId::CompositeSync:
            return Ref{&v.csync};
        case SettingId::ForcedScandoubler:
            return Ref{&v.forced_scandoubler};
        case SettingId::VgaScaler:
            return Ref{&v.vga_scaler};
        case SettingId::VgaSog:
            return Ref{&v.vga_sog};
        case SettingId::KeyrahMode:
            return Ref{&v.keyrah_mode};
        case SettingId::ResetCombo:
            return Ref{&v.reset_combo};
        case SettingId::KeyMenuAsRgui:
            return Ref{&v.key_menu_as_rgui};
        case SettingId::VideoMode:
            return Ref{Text{v.video_mode}};
        case SettingId::VideoModePal:
            return Ref{Text{v.video_mode_pal}};
        case SettingId::VideoModeNtsc:
            return Ref{Text{v.video_mode_ntsc}};
        case SettingId::VideoInfo:
            return Ref{&v.video_info};
        case SettingId::VsyncAdjust:
            return Ref{&v.vsync_adjust};
        case SettingId::HdmiAudio96k:
            return Ref{&v.hdmi_audio_96k};
        case SettingId::DviMode:
            return Ref{&v.dvi_mode};
        case SettingId::HdmiLimited:
            return Ref{&v.hdmi_limited};
        case SettingId::HdmiCec:
            return Ref{&v.hdmi_cec};
        case SettingId::HdmiCecSleep:
            return Ref{&v.hdmi_cec_sleep};
        case SettingId::HdmiCecWake:
            return Ref{&v.hdmi_cec_wake};
        case SettingId::HdmiCecInputMode:
            return Ref{&v.hdmi_cec_input_mode};
        case SettingId::HdmiCecPowerOn:
            return Ref{&v.hdmi_cec_power_on};
        case SettingId::HdmiCecClock:
            return Ref{&v.hdmi_cec_clock};
        case SettingId::KbdNomouse:
            return Ref{&v.kbd_nomouse};
        case SettingId::MouseThrottle:
            return Ref{&v.mouse_throttle};
        case SettingId::Bootscreen:
            return Ref{&v.bootscreen};
        case SettingId::VscaleMode:
            return Ref{&v.vscale_mode};
        case SettingId::VscaleBorder:
            return Ref{&v.vscale_border};
        case SettingId::RbfHideDatecode:
            return Ref{&v.rbf_hide_datecode};
        case SettingId::MenuPal:
            return Ref{&v.menu_pal};
        case SettingId::Bootcore:
            return Ref{Text{v.bootcore}};
        case SettingId::BootcoreTimeout:
            return Ref{&v.bootcore_timeout};
        case SettingId::Font:
            return Ref{Text{v.font}};
        case SettingId::FbSize:
            return Ref{&v.fb_size};
        case SettingId::FbTerminal:
            return Ref{&v.fb_terminal};
        case SettingId::OsdTimeout:
            return Ref{&v.osd_timeout};
        case SettingId::DirectVideo:
            return Ref{&v.direct_video};
        case SettingId::OsdRotate:
            return Ref{&v.osd_rotate};
        case SettingId::Deadzone:
            return Ref{Slots{v.controller_deadzone}};
        case SettingId::GamepadDefaults:
            return Ref{&v.gamepad_defaults};
        case SettingId::Recents:
            return Ref{&v.recents};
        case SettingId::ControllerInfo:
            return Ref{&v.controller_info};
        case SettingId::RefreshMin:
            return Ref{&v.refresh_min};
        case SettingId::RefreshMax:
            return Ref{&v.refresh_max};
        case SettingId::JammaVid:
            return Ref{&v.jamma_vid};
        case SettingId::JammaPid:
            return Ref{&v.jamma_pid};
        case SettingId::Jamma2Vid:
            return Ref{&v.jamma2_vid};
        case SettingId::Jamma2Pid:
            return Ref{&v.jamma2_pid};
        case SettingId::SniperMode:
            return Ref{&v.sniper_mode};
        case SettingId::BrowseExpand:
            return Ref{&v.browse_expand};
        case SettingId::Logo:
            return Ref{&v.logo};
        case SettingId::SharedFolder:
            return Ref{Text{v.shared_folder}};
        case SettingId::NoMergeVid:
            return Ref{&v.no_merge_vid};
        case SettingId::NoMergePid:
            return Ref{&v.no_merge_pid};
        case SettingId::NoMergeVidpid:
            return Ref{List{v.no_merge_vidpid}};
        case SettingId::CustomAspectRatio1:
            return Ref{Text{v.custom_aspect_ratio[0]}};
        case SettingId::CustomAspectRatio2:
            return Ref{Text{v.custom_aspect_ratio[1]}};
        case SettingId::SpinnerVid:
            return Ref{&v.spinner_vid};
        case SettingId::SpinnerPid:
            return Ref{&v.spinner_pid};
        case SettingId::SpinnerAxis:
            return Ref{&v.spinner_axis};
        case SettingId::SpinnerThrottle:
            return Ref{&v.spinner_throttle};
        case SettingId::AfilterDefault:
            return Ref{Text{v.afilter_default}};
        case SettingId::VfilterDefault:
            return Ref{Text{v.vfilter_default}};
        case SettingId::VfilterVerticalDefault:
            return Ref{Text{v.vfilter_vertical_default}};
        case SettingId::VfilterScanlinesDefault:
            return Ref{Text{v.vfilter_scanlines_default}};
        case SettingId::ShmaskDefault:
            return Ref{Text{v.shmask_default}};
        case SettingId::ShmaskModeDefault:
            return Ref{&v.shmask_mode_default};
        case SettingId::PresetDefault:
            return Ref{Text{v.preset_default}};
        case SettingId::LogFileEntry:
            return Ref{&v.log_file_entry};
        case SettingId::BtAutoDisconnect:
            return Ref{&v.bt_auto_disconnect};
        case SettingId::BtResetBeforePair:
            return Ref{&v.bt_reset_before_pair};
        case SettingId::Waitmount:
            return Ref{Text{v.waitmount}};
        case SettingId::Rumble:
            return Ref{&v.rumble};
        case SettingId::WheelForce:
            return Ref{&v.wheel_force};
        case SettingId::WheelRange:
            return Ref{&v.wheel_range};
        case SettingId::HdmiGameMode:
            return Ref{&v.hdmi_game_mode};
        case SettingId::VrrMode:
            return Ref{&v.vrr_mode};
        case SettingId::VrrVesaFramerate:
            return Ref{&v.vrr_vesa_framerate};
        case SettingId::VideoOff:
            return Ref{&v.video_off};
        case SettingId::VideoOffLogo:
            return Ref{&v.video_off_logo};
        case SettingId::Player1Controller:
            return Ref{Slots{v.player_controller[0]}};
        case SettingId::Player2Controller:
            return Ref{Slots{v.player_controller[1]}};
        case SettingId::Player3Controller:
            return Ref{Slots{v.player_controller[2]}};
        case SettingId::Player4Controller:
            return Ref{Slots{v.player_controller[3]}};
        case SettingId::Player5Controller:
            return Ref{Slots{v.player_controller[4]}};
        case SettingId::Player6Controller:
            return Ref{Slots{v.player_controller[5]}};
        case SettingId::DisableAutofire:
            return Ref{&v.disable_autofire};
        case SettingId::VideoBrightness:
            return Ref{&v.video_brightness};
        case SettingId::VideoContrast:
            return Ref{&v.video_contrast};
        case SettingId::VideoSaturation:
            return Ref{&v.video_saturation};
        case SettingId::VideoHue:
            return Ref{&v.video_hue};
        case SettingId::VideoGainOffset:
            return Ref{Text{v.video_gain_offset}};
        case SettingId::Hdr:
            return Ref{&v.hdr};
        case SettingId::HdrMaxNits:
            return Ref{&v.hdr_max_nits};
        case SettingId::HdrAvgNits:
            return Ref{&v.hdr_avg_nits};
        case SettingId::VgaMode:
            return Ref{Text{v.vga_mode}};
        case SettingId::NtscMode:
            return Ref{&v.ntsc_mode};
        case SettingId::ControllerUniqueMapping:
            return Ref{List{v.controller_unique_mapping}};
        case SettingId::OsdLock:
            return Ref{Text{v.osd_lock}};
        case SettingId::OsdLockTime:
            return Ref{&v.osd_lock_time};
        case SettingId::Debug:
            return Ref{&v.debug};
        case SettingId::Lookahead:
            return Ref{&v.lookahead};
        case SettingId::Main:
            return Ref{Text{v.main}};
        case SettingId::VfilterInterlaceDefault:
            return Ref{Text{v.vfilter_interlace_default}};
        case SettingId::AutofireRates:
            return Ref{Text{v.autofire_rates}};
        case SettingId::AutofireOnDirections:
            return Ref{&v.autofire_on_directions};
        case SettingId::ScreenshotImageFormat:
            return Ref{Text{v.screenshot_image_format}};
        case SettingId::Xbe2Shift:
            return Ref{&v.xbe2_shift};
        case SettingId::SpdQuirk:
            return Ref{&v.spd_quirk};
        case SettingId::HdmiOff:
            return Ref{&v.hdmi_off};
        case SettingId::KeyboardAsJoystick:
            return Ref{List{v.keyboard_as_joystick}};
        case SettingId::SanityCheck:
            return Ref{&v.sanity_check};
        case SettingId::ScanrateLock:
            return Ref{&v.scanrate_lock};
        case SettingId::OsdStyle:
            return Ref{&v.osd_style};
        case SettingId::HdOsdFps:
            return Ref{&v.hd_osd_fps};
        case SettingId::HdTheme:
            return Ref{&v.hd_theme};
        case SettingId::HdLayout:
            return Ref{&v.hd_layout};
        case SettingId::HdColors:
            return Ref{&v.hd_colors};
        case SettingId::HdGameDisplay:
            return Ref{&v.hd_game_display};
        case SettingId::HdMenuOpacity:
            return Ref{&v.hd_menu_opacity};
        case SettingId::Autosave:
            return Ref{&v.autosave};
        case SettingId::AutosaveInfo:
            return Ref{&v.autosave_info};
        case SettingId::HdStreamPrivacy:
            return Ref{&v.hd_stream_privacy};
        case SettingId::MenuSwapConfirm:
            return Ref{&v.menu_swap_confirm};
        case SettingId::HdTextSize:
            return Ref{&v.hd_text_size};
        case SettingId::HdHighContrast:
            return Ref{&v.hd_high_contrast};
        case SettingId::HdReduceTransparency:
            return Ref{&v.hd_reduce_transparency};
        case SettingId::Api:
            return Ref{&v.api};
        case SettingId::ScreenshotInfo:
            return Ref{&v.screenshot_info};
        case SettingId::RememberLastCore:
            return Ref{&v.remember_last_core};
        case SettingId::DpadThreshold:
            return Ref{&v.dpad_threshold};
        case SettingId::AutosaveBackups:
            return Ref{&v.autosave_backups};
        case SettingId::VsyncAdjustMethod:
            return Ref{Text{v.vsync_adjust_method}};
        case SettingId::kCount:
            break;
    }
    return Ref{Text{}};
}

[[nodiscard]] constexpr std::uint32_t stored_bits(const FieldView& field) noexcept {
    if (const auto* u8 = std::get_if<const std::uint8_t*>(&field))
        return **u8;
    if (const auto* flag = std::get_if<const bool*>(&field))
        return **flag ? 1U : 0U;
    if (const auto* u16 = std::get_if<const std::uint16_t*>(&field))
        return **u16;
    if (const auto* i16 = std::get_if<const std::int16_t*>(&field))
        return static_cast<std::uint16_t>(**i16);
    if (const auto* i32 = std::get_if<const std::int32_t*>(&field))
        return static_cast<std::uint32_t>(**i32);
    if (const auto* u32 = std::get_if<const std::uint32_t*>(&field))
        return **u32;
    if (const auto* f32 = std::get_if<const float*>(&field))
        return std::bit_cast<std::uint32_t>(**f32);
    return 0;
}

template <class F>
consteval bool def_matches(std::int64_t def, const F& field) {
    if constexpr (std::is_floating_point_v<F>) {
        return def == 0 && field == F{};
    } else {
        return def == field;
    }
}

consteval bool default_agrees(const ConfigValues& d, RowId row) {
    const Option& o = option_at(row);

    if (o.length != 0)
        return true;
    const std::int64_t def = o.shape.as_int().def;
    const FieldView field = field_of(d, setting_of(row));
    if (const auto* u8 = std::get_if<const std::uint8_t*>(&field))
        return def_matches(def, **u8);
    if (const auto* flag = std::get_if<const bool*>(&field))
        return def_matches(def, **flag);
    if (const auto* u16 = std::get_if<const std::uint16_t*>(&field))
        return def_matches(def, **u16);
    if (const auto* i16 = std::get_if<const std::int16_t*>(&field))
        return def_matches(def, **i16);
    if (const auto* i32 = std::get_if<const std::int32_t*>(&field))
        return def_matches(def, **i32);
    if (const auto* u32 = std::get_if<const std::uint32_t*>(&field))
        return def_matches(def, **u32);
    if (const auto* f32 = std::get_if<const float*>(&field))
        return def_matches(def, **f32);
    return false;
}

consteval bool defaults_agree() {

    const ConfigValues d{};
    return every_row([&d](RowId row) { return default_agrees(d, row); });
}

static_assert(
    defaults_agree(),
    "OptionShape::Int::def must agree with ConfigValues' "
    "initializers"
);

using ArrayAppendSeen = infra::IndexedArray<bool, kNumIniOptions + kNumExtOptions, RowId>;

}
