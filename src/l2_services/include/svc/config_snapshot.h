// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "hal/rate_method.h"
#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "proto/autosave_policy.h"
#include "proto/osd_rotation.h"
#include "proto/save_stage_types.h"
#include "svc/bootcore_delay.h"
#include "svc/config/menu_confirm.h"
#include "svc/config/setting_number.h"
#include "svc/types.h"

namespace mister::svc {

inline constexpr std::uint8_t kAutosaveInfoDefaultSeconds = 3;

inline constexpr std::uint8_t kAutosaveBackupsDefault = 3;
static_assert(
    proto::SaveCopyCount{kAutosaveBackupsDefault} == proto::kSaveCopiesDefault,
    "the keeper starts from the same count as the INI"
);

struct ConfigValues {
    std::uint32_t keyrah_mode = 0;
    std::uint8_t forced_scandoubler = 0;
    std::uint8_t key_menu_as_rgui = 0;
    std::uint8_t reset_combo = 0;
    std::uint8_t csync = 1;
    std::uint8_t vga_scaler = 0;
    std::uint8_t vga_sog = 0;
    std::uint8_t hdmi_audio_96k = 0;
    std::uint8_t dvi_mode = 2;
    std::uint8_t hdmi_limited = 0;
    std::uint8_t hdmi_cec = 0;
    std::uint8_t hdmi_cec_sleep = 0;
    std::uint8_t hdmi_cec_wake = 0;
    std::uint8_t hdmi_cec_input_mode = 1;
    std::uint8_t hdmi_cec_power_on = 1;
    float hdmi_cec_clock = 0.0f;
    std::uint8_t direct_video = 0;
    std::uint8_t video_info = 0;
    float refresh_min = 0.0f;
    float refresh_max = 0.0f;
    std::uint8_t controller_info = 6;
    std::uint8_t vsync_adjust = 0;
    std::uint8_t kbd_nomouse = 0;
    std::uint8_t mouse_throttle = 0;
    std::uint8_t bootscreen = 1;
    std::uint8_t vscale_mode = 0;
    std::uint16_t vscale_border = 0;
    std::uint8_t rbf_hide_datecode = 0;
    std::uint8_t menu_pal = 0;
    std::int16_t bootcore_timeout = 0;
    std::uint8_t fb_size = 0;
    std::uint8_t fb_terminal = 1;
    std::uint8_t osd_rotate = 0;
    std::uint16_t osd_timeout = 0;
    std::uint8_t gamepad_defaults = 0;
    std::uint8_t recents = 0;
    std::uint16_t jamma_vid = 0;
    std::uint16_t jamma_pid = 0;
    std::uint16_t jamma2_vid = 0;
    std::uint16_t jamma2_pid = 0;
    std::uint16_t no_merge_vid = 0;
    std::uint16_t no_merge_pid = 0;
    std::uint32_t no_merge_vidpid[256]{};
    std::uint16_t spinner_vid = 0;
    std::uint16_t spinner_pid = 0;
    std::int32_t spinner_throttle = 0;
    std::uint8_t spinner_axis = 0;
    std::uint8_t sniper_mode = 0;
    std::uint8_t browse_expand = 1;
    std::uint8_t logo = 1;
    std::uint8_t log_file_entry = 0;
    std::uint8_t shmask_mode_default = 0;
    std::int32_t bt_auto_disconnect = 0;
    std::uint8_t bt_reset_before_pair = 0;
    char bootcore[256]{};
    char video_mode[1024]{};
    char video_mode_pal[1024]{};
    char video_mode_ntsc[1024]{};
    char font[1024]{};
    char shared_folder[1024]{};
    char waitmount[1024]{};
    char custom_aspect_ratio[2][16]{};
    char afilter_default[1023]{};
    char vfilter_default[1023]{};
    char vfilter_vertical_default[1023]{};
    char vfilter_scanlines_default[1023]{};
    char shmask_default[1023]{};
    char preset_default[1023]{};
    char player_controller[6][8][256]{};
    char controller_deadzone[32][256]{};
    std::uint8_t rumble = 1;
    std::uint8_t wheel_force = 50;
    std::uint16_t wheel_range = 0;
    std::uint8_t hdmi_game_mode = 0;
    std::uint8_t vrr_mode = 0;
    std::uint8_t vrr_vesa_framerate = 0;
    std::uint16_t video_off = 0;
    std::uint8_t video_off_logo = 0;
    std::uint8_t disable_autofire = 0;
    std::uint8_t video_brightness = 50;
    std::uint8_t video_contrast = 50;
    std::uint8_t video_saturation = 100;
    std::uint16_t video_hue = 0;
    char video_gain_offset[256] = "1, 0, 1, 0, 1, 0";
    std::uint8_t hdr = 0;
    std::uint16_t hdr_max_nits = 1000;
    std::uint16_t hdr_avg_nits = 250;
    char vga_mode[16]{};
    std::uint8_t vga_mode_int = 0;
    std::uint8_t ntsc_mode = 0;
    std::uint32_t controller_unique_mapping[256]{};
    char osd_lock[25]{};
    std::uint16_t osd_lock_time = 0;
    std::uint8_t debug = 0;
    std::uint8_t lookahead = 1;
    char main[1024] = "MiSTer";
    char vfilter_interlace_default[1023]{};
    char autofire_rates[3072] = "10,15,30";
    std::uint8_t autofire_on_directions = 0;
    char screenshot_image_format[16] = "png";
    std::uint16_t xbe2_shift = 0;
    std::uint8_t spd_quirk = 0;
    std::uint16_t hdmi_off = 0;
    std::uint32_t keyboard_as_joystick[256]{};

    std::uint8_t sanity_check = 0;

    std::uint8_t scanrate_lock = 0;
    std::uint8_t osd_style = 1;
    std::uint8_t hd_osd_fps = 10;
    std::uint8_t hd_theme = 0;
    std::uint8_t hd_layout = 0xFF;
    std::uint8_t hd_colors = 0xFF;
    std::uint8_t hd_game_display = 0;
    std::uint8_t hd_menu_opacity = 85;
    std::uint8_t autosave = 1;
    std::uint8_t autosave_info = kAutosaveInfoDefaultSeconds;
    bool hd_stream_privacy = true;
    bool menu_swap_confirm = false;

    bool hd_text_size = false;
    bool hd_high_contrast = false;
    bool hd_reduce_transparency = false;
    bool api = false;
    bool screenshot_info = true;
    bool remember_last_core = false;
    std::uint8_t dpad_threshold = 50;
    std::uint8_t autosave_backups = kAutosaveBackupsDefault;
    char vsync_adjust_method[16] = "auto";

    std::uint8_t alt_ini = 0;
    bool second_pass_ran = false;
};

class ConfigSnapshot {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    using AspectTexts = std::
        array<std::string_view, std::extent_v<decltype(ConfigValues::custom_aspect_ratio)>>;
    using DeadzoneRows = std::
        array<std::string_view, std::extent_v<decltype(ConfigValues::controller_deadzone)>>;
    using PlayerRows = std::array<
        std::array<std::string_view, std::extent_v<decltype(ConfigValues::player_controller), 1>>,
        std::extent_v<decltype(ConfigValues::player_controller)>>;

    using IdListImage = std::
        span<const std::uint32_t, std::extent_v<decltype(ConfigValues::no_merge_vidpid)>>;
    static constexpr std::size_t
        kAspectTextBytes = std::extent_v<decltype(ConfigValues::custom_aspect_ratio), 1>;

    ConfigSnapshot() = default;

    ConfigSnapshot(const ConfigValues& v) noexcept : values_(v) {}

    explicit ConfigSnapshot(ConfigValues&& v) noexcept : values_(std::move(v)) {}

    [[nodiscard]] const ConfigValues& values() const noexcept { return values_; }

    [[nodiscard]] constexpr std::uint32_t keyrah_mode_ini() const noexcept {
        return values_.keyrah_mode;
    }

    [[nodiscard]] constexpr bool forced_scandoubler() const noexcept {
        return values_.forced_scandoubler != 0;
    }

    [[nodiscard]] constexpr bool key_menu_as_rgui() const noexcept {
        return values_.key_menu_as_rgui != 0;
    }

    [[nodiscard]] constexpr std::uint8_t reset_combo_ini() const noexcept {
        return values_.reset_combo;
    }

    [[nodiscard]] constexpr bool csync() const noexcept { return values_.csync != 0; }

    [[nodiscard]] constexpr bool vga_scaler() const noexcept { return values_.vga_scaler != 0; }

    [[nodiscard]] constexpr bool vga_sog() const noexcept { return values_.vga_sog != 0; }

    [[nodiscard]] constexpr bool hdmi_audio_96k() const noexcept {
        return values_.hdmi_audio_96k != 0;
    }

    [[nodiscard]] constexpr std::uint8_t dvi_mode_ini() const noexcept { return values_.dvi_mode; }

    [[nodiscard]] constexpr std::uint8_t hdmi_limited_ini() const noexcept {
        return values_.hdmi_limited;
    }

    [[nodiscard]] constexpr bool hdmi_cec() const noexcept { return values_.hdmi_cec != 0; }

    [[nodiscard]] constexpr bool hdmi_cec_sleep() const noexcept {
        return values_.hdmi_cec_sleep != 0;
    }

    [[nodiscard]] constexpr bool hdmi_cec_wake() const noexcept {
        return values_.hdmi_cec_wake != 0;
    }

    [[nodiscard]] constexpr bool hdmi_cec_input_mode() const noexcept {
        return values_.hdmi_cec_input_mode != 0;
    }

    [[nodiscard]] constexpr bool hdmi_cec_power_on() const noexcept {
        return values_.hdmi_cec_power_on != 0;
    }

    [[nodiscard]] constexpr float hdmi_cec_clock_ini() const noexcept {
        return values_.hdmi_cec_clock;
    }

    [[nodiscard]] constexpr DirectVideo direct_video() const noexcept {
        return direct_video_of(values_.direct_video);
    }

    [[nodiscard]] constexpr std::chrono::seconds video_info() const noexcept {
        return std::chrono::seconds{values_.video_info};
    }

    [[nodiscard]] constexpr float refresh_min_ini() const noexcept { return values_.refresh_min; }

    [[nodiscard]] constexpr float refresh_max_ini() const noexcept { return values_.refresh_max; }

    [[nodiscard]] constexpr std::chrono::seconds controller_info() const noexcept {
        return std::chrono::seconds{values_.controller_info};
    }

    [[nodiscard]] constexpr std::uint8_t vsync_adjust_ini() const noexcept {
        return values_.vsync_adjust;
    }

    [[nodiscard]] constexpr bool kbd_nomouse() const noexcept { return values_.kbd_nomouse != 0; }

    [[nodiscard]] constexpr MouseThrottle mouse_throttle() const noexcept {
        return MouseThrottle::of(values_.mouse_throttle);
    }

    [[nodiscard]] constexpr bool bootscreen() const noexcept { return values_.bootscreen != 0; }

    [[nodiscard]] constexpr VscaleMode vscale_mode() const noexcept {
        const std::size_t i = values_.vscale_mode;
        return i < kVscaleModes.size() ? kVscaleModes[i] : VscaleMode::Fit;
    }

    [[nodiscard]] constexpr std::uint16_t vscale_border_ini() const noexcept {
        return values_.vscale_border;
    }

    [[nodiscard]] constexpr bool rbf_hide_datecode() const noexcept {
        return values_.rbf_hide_datecode != 0;
    }

    [[nodiscard]] constexpr bool menu_pal() const noexcept { return values_.menu_pal != 0; }

    [[nodiscard]] constexpr BootcoreDelay bootcore_delay() const noexcept {
        return BootcoreDelay::of(values_.bootcore_timeout);
    }

    [[nodiscard]] constexpr std::uint8_t fb_size_ini() const noexcept { return values_.fb_size; }

    [[nodiscard]] constexpr bool fb_terminal() const noexcept { return values_.fb_terminal != 0; }

    [[nodiscard]] constexpr bool fb_terminal_crt() const noexcept {
        constexpr std::uint8_t kCrt = 2;
        return values_.fb_terminal == kCrt;
    }

    [[nodiscard]] constexpr proto::OsdRotate osd_rotate() const noexcept {
        return proto::osd_rotate_of_ini(values_.osd_rotate);
    }

    [[nodiscard]] constexpr std::chrono::seconds osd_timeout() const noexcept {
        return std::chrono::seconds{values_.osd_timeout};
    }

    [[nodiscard]] constexpr bool gamepad_defaults() const noexcept {
        return values_.gamepad_defaults != 0;
    }

    [[nodiscard]] constexpr bool recents() const noexcept { return values_.recents != 0; }

    [[nodiscard]] constexpr Vid jamma_vid() const noexcept { return Vid{values_.jamma_vid}; }

    [[nodiscard]] constexpr Pid jamma_pid() const noexcept { return Pid{values_.jamma_pid}; }

    [[nodiscard]] constexpr Vid jamma2_vid() const noexcept { return Vid{values_.jamma2_vid}; }

    [[nodiscard]] constexpr Pid jamma2_pid() const noexcept { return Pid{values_.jamma2_pid}; }

    [[nodiscard]] constexpr Vid no_merge_vid() const noexcept { return Vid{values_.no_merge_vid}; }

    [[nodiscard]] constexpr Pid no_merge_pid() const noexcept { return Pid{values_.no_merge_pid}; }

    [[nodiscard]] IdListImage no_merge_vidpid_ini() const& noexcept {
        return IdListImage{values_.no_merge_vidpid};
    }

    IdListImage no_merge_vidpid_ini() const&& = delete;

    [[nodiscard]] constexpr Vid spinner_vid() const noexcept { return Vid{values_.spinner_vid}; }

    [[nodiscard]] constexpr Pid spinner_pid() const noexcept { return Pid{values_.spinner_pid}; }

    [[nodiscard]] constexpr std::int32_t spinner_throttle_ini() const noexcept {
        return values_.spinner_throttle;
    }

    [[nodiscard]] constexpr std::uint8_t spinner_axis_ini() const noexcept {
        return values_.spinner_axis;
    }

    [[nodiscard]] constexpr bool sniper_mode() const noexcept { return values_.sniper_mode != 0; }

    [[nodiscard]] constexpr bool browse_expand() const noexcept {
        return values_.browse_expand != 0;
    }

    [[nodiscard]] constexpr bool logo() const noexcept { return values_.logo != 0; }

    [[nodiscard]] constexpr bool log_file_entry() const noexcept {
        return values_.log_file_entry != 0;
    }

    [[nodiscard]] constexpr std::uint8_t shmask_mode_default_ini() const noexcept {
        return values_.shmask_mode_default;
    }

    [[nodiscard]] constexpr std::int32_t bt_auto_disconnect_ini() const noexcept {
        return values_.bt_auto_disconnect;
    }

    [[nodiscard]] constexpr bool bt_reset_before_pair() const noexcept {
        return values_.bt_reset_before_pair != 0;
    }

    [[nodiscard]] std::string_view bootcore() const& noexcept {
        return infra::text_until_nul(std::span{values_.bootcore});
    }

    std::string_view bootcore() const&& = delete;

    [[nodiscard]] std::string_view video_mode() const& noexcept {
        return infra::text_until_nul(std::span{values_.video_mode});
    }

    std::string_view video_mode() const&& = delete;

    [[nodiscard]] std::string_view video_mode_pal() const& noexcept {
        return infra::text_until_nul(std::span{values_.video_mode_pal});
    }

    std::string_view video_mode_pal() const&& = delete;

    [[nodiscard]] std::string_view video_mode_ntsc() const& noexcept {
        return infra::text_until_nul(std::span{values_.video_mode_ntsc});
    }

    std::string_view video_mode_ntsc() const&& = delete;

    [[nodiscard]] std::string_view font() const& noexcept {
        return infra::text_until_nul(std::span{values_.font});
    }

    std::string_view font() const&& = delete;

    [[nodiscard]] std::string_view shared_folder() const& noexcept {
        return infra::text_until_nul(std::span{values_.shared_folder});
    }

    std::string_view shared_folder() const&& = delete;

    [[nodiscard]] std::string_view waitmount() const& noexcept {
        return infra::text_until_nul(std::span{values_.waitmount});
    }

    std::string_view waitmount() const&& = delete;

    [[nodiscard]] AspectTexts custom_aspect_ratios() const& noexcept {
        AspectTexts out{};
        std::ranges::transform(values_.custom_aspect_ratio, out.begin(), [](const auto& slot) {
            return infra::text_until_nul(std::span{slot});
        });
        return out;
    }

    AspectTexts custom_aspect_ratios() const&& = delete;

    [[nodiscard]] std::string_view afilter_default() const& noexcept {
        return infra::text_until_nul(std::span{values_.afilter_default});
    }

    std::string_view afilter_default() const&& = delete;

    [[nodiscard]] std::string_view vfilter_default() const& noexcept {
        return infra::text_until_nul(std::span{values_.vfilter_default});
    }

    std::string_view vfilter_default() const&& = delete;

    [[nodiscard]] std::string_view vfilter_vertical_default() const& noexcept {
        return infra::text_until_nul(std::span{values_.vfilter_vertical_default});
    }

    std::string_view vfilter_vertical_default() const&& = delete;

    [[nodiscard]] std::string_view vfilter_scanlines_default() const& noexcept {
        return infra::text_until_nul(std::span{values_.vfilter_scanlines_default});
    }

    std::string_view vfilter_scanlines_default() const&& = delete;

    [[nodiscard]] std::string_view shmask_default() const& noexcept {
        return infra::text_until_nul(std::span{values_.shmask_default});
    }

    std::string_view shmask_default() const&& = delete;

    [[nodiscard]] std::string_view preset_default() const& noexcept {
        return infra::text_until_nul(std::span{values_.preset_default});
    }

    std::string_view preset_default() const&& = delete;

    [[nodiscard]] PlayerRows player_controller_rows() const& noexcept {
        PlayerRows out{};
        std::ranges::transform(values_.player_controller, out.begin(), [](const auto& player) {
            PlayerRows::value_type locks{};
            std::ranges::transform(player, locks.begin(), [](const auto& row) {
                return infra::text_until_nul(std::span{row});
            });
            return locks;
        });
        return out;
    }

    PlayerRows player_controller_rows() const&& = delete;

    [[nodiscard]] DeadzoneRows deadzone_rows() const& noexcept {
        DeadzoneRows out{};
        std::ranges::transform(values_.controller_deadzone, out.begin(), [](const auto& row) {
            return infra::text_until_nul(std::span{row});
        });
        return out;
    }

    DeadzoneRows deadzone_rows() const&& = delete;

    [[nodiscard]] constexpr bool rumble() const noexcept { return values_.rumble != 0; }

    [[nodiscard]] constexpr std::uint8_t wheel_force_ini() const noexcept {
        return values_.wheel_force;
    }

    [[nodiscard]] constexpr std::uint16_t wheel_range_ini() const noexcept {
        return values_.wheel_range;
    }

    [[nodiscard]] constexpr bool hdmi_game_mode() const noexcept {
        return values_.hdmi_game_mode != 0;
    }

    [[nodiscard]] constexpr std::uint8_t vrr_mode_ini() const noexcept { return values_.vrr_mode; }

    [[nodiscard]] constexpr std::uint8_t vrr_vesa_framerate_ini() const noexcept {
        return values_.vrr_vesa_framerate;
    }

    [[nodiscard]] constexpr std::chrono::seconds video_off() const noexcept {
        return std::chrono::seconds{values_.video_off};
    }

    [[nodiscard]] constexpr bool video_off_logo() const noexcept {
        return values_.video_off_logo != 0;
    }

    [[nodiscard]] constexpr bool disable_autofire() const noexcept {
        return values_.disable_autofire != 0;
    }

    [[nodiscard]] constexpr std::optional<infra::Percent> video_brightness() const noexcept {
        return infra::Percent::of(values_.video_brightness);
    }

    [[nodiscard]] constexpr std::optional<infra::Percent> video_contrast() const noexcept {
        return infra::Percent::of(values_.video_contrast);
    }

    [[nodiscard]] constexpr std::optional<infra::Percent> video_saturation() const noexcept {
        return infra::Percent::of(values_.video_saturation);
    }

    [[nodiscard]] constexpr std::uint16_t video_hue_ini() const noexcept {
        return values_.video_hue;
    }

    [[nodiscard]] std::string_view video_gain_offset() const& noexcept {
        return infra::text_until_nul(std::span{values_.video_gain_offset});
    }

    std::string_view video_gain_offset() const&& = delete;

    [[nodiscard]] constexpr std::uint8_t hdr_ini() const noexcept { return values_.hdr; }

    [[nodiscard]] constexpr std::uint16_t hdr_max_nits_ini() const noexcept {
        return values_.hdr_max_nits;
    }

    [[nodiscard]] constexpr std::uint16_t hdr_avg_nits_ini() const noexcept {
        return values_.hdr_avg_nits;
    }

    [[nodiscard]] constexpr std::uint8_t vga_mode_ini() const noexcept {
        return values_.vga_mode_int;
    }

    [[nodiscard]] constexpr std::uint8_t ntsc_mode_ini() const noexcept {
        return values_.ntsc_mode;
    }

    [[nodiscard]] IdListImage controller_unique_mapping_ini() const& noexcept {
        return IdListImage{values_.controller_unique_mapping};
    }

    IdListImage controller_unique_mapping_ini() const&& = delete;

    [[nodiscard]] std::string_view osd_lock() const& noexcept {
        return infra::text_until_nul(std::span{values_.osd_lock});
    }

    std::string_view osd_lock() const&& = delete;

    [[nodiscard]] constexpr std::chrono::seconds osd_lock_time() const noexcept {
        return std::chrono::seconds{values_.osd_lock_time};
    }

    [[nodiscard]] constexpr std::uint8_t debug_ini() const noexcept { return values_.debug; }

    [[nodiscard]] constexpr bool lookahead() const noexcept { return values_.lookahead != 0; }

    [[nodiscard]] std::string_view main_binary() const& noexcept {
        return infra::text_until_nul(std::span{values_.main});
    }

    std::string_view main_binary() const&& = delete;

    [[nodiscard]] std::string_view vfilter_interlace_default() const& noexcept {
        return infra::text_until_nul(std::span{values_.vfilter_interlace_default});
    }

    std::string_view vfilter_interlace_default() const&& = delete;

    [[nodiscard]] std::string_view autofire_rates() const& noexcept {
        return infra::text_until_nul(std::span{values_.autofire_rates});
    }

    std::string_view autofire_rates() const&& = delete;

    [[nodiscard]] constexpr bool autofire_on_directions() const noexcept {
        return values_.autofire_on_directions != 0;
    }

    [[nodiscard]] std::string_view screenshot_image_format() const& noexcept {
        return infra::text_until_nul(std::span{values_.screenshot_image_format});
    }

    std::string_view screenshot_image_format() const&& = delete;

    [[nodiscard]] constexpr EvdevCode xbe2_shift() const noexcept {
        return EvdevCode{values_.xbe2_shift};
    }

    [[nodiscard]] constexpr std::uint8_t spd_quirk_ini() const noexcept {
        return values_.spd_quirk;
    }

    [[nodiscard]] constexpr std::chrono::minutes hdmi_off() const noexcept {
        return std::chrono::minutes{values_.hdmi_off};
    }

    [[nodiscard]] IdListImage keyboard_as_joystick_ini() const& noexcept {
        return IdListImage{values_.keyboard_as_joystick};
    }

    IdListImage keyboard_as_joystick_ini() const&& = delete;

    [[nodiscard]] constexpr bool sanity_check() const noexcept { return values_.sanity_check != 0; }

    [[nodiscard]] constexpr bool scanrate_lock() const noexcept {
        return values_.scanrate_lock != 0;
    }

    [[nodiscard]] constexpr bool hd_style() const noexcept {
        return values_.osd_style == kOsdStyleHd;
    }

    [[nodiscard]] constexpr std::uint8_t hd_osd_fps_ini() const noexcept {
        return values_.hd_osd_fps;
    }

    [[nodiscard]] constexpr std::uint8_t hd_theme_ini() const noexcept { return values_.hd_theme; }

    [[nodiscard]] constexpr std::uint8_t hd_layout_ini() const noexcept {
        return values_.hd_layout;
    }

    [[nodiscard]] constexpr std::uint8_t hd_colors_ini() const noexcept {
        return values_.hd_colors;
    }

    [[nodiscard]] constexpr std::uint8_t hd_game_display_ini() const noexcept {
        return values_.hd_game_display;
    }

    [[nodiscard]] constexpr std::uint8_t hd_menu_opacity_ini() const noexcept {
        return values_.hd_menu_opacity;
    }

    [[nodiscard]] constexpr bool autosave() const noexcept { return values_.autosave != 0; }

    [[nodiscard]] constexpr std::chrono::seconds autosave_info() const noexcept {
        return std::chrono::seconds{values_.autosave_info};
    }

    [[nodiscard]] hal::RateMethod vsync_adjust_method() const noexcept {
        const std::string_view word = infra::text_until_nul(std::span{values_.vsync_adjust_method});
        if (infra::ieq(word, "clock"))
            return hal::RateMethod::Clock;
        if (infra::ieq(word, "genlock"))
            return hal::RateMethod::Genlock;
        return hal::RateMethod::Auto;
    }

    [[nodiscard]] constexpr proto::SaveCopyCount autosave_backups() const noexcept {
        return proto::SaveCopyCount{values_.autosave_backups};
    }

    [[nodiscard]] constexpr MenuConfirm menu_confirm() const noexcept {
        return menu_confirm_of(SettingNumber{values_.menu_swap_confirm});
    }

    [[nodiscard]] constexpr bool hd_text_size() const noexcept { return values_.hd_text_size; }

    [[nodiscard]] constexpr bool hd_high_contrast() const noexcept {
        return values_.hd_high_contrast;
    }

    [[nodiscard]] constexpr bool hd_reduce_transparency() const noexcept {
        return values_.hd_reduce_transparency;
    }

    [[nodiscard]] constexpr bool api() const noexcept { return values_.api; }

    [[nodiscard]] constexpr bool screenshot_info() const noexcept {
        return values_.screenshot_info;
    }

    [[nodiscard]] constexpr bool remember_last_core() const noexcept {
        return values_.remember_last_core;
    }

    [[nodiscard]] constexpr std::uint8_t dpad_threshold_ini() const noexcept {
        return values_.dpad_threshold;
    }

private:
    friend class ConfigBuilder;
    static constexpr std::uint8_t kOsdStyleHd = 1;

    static constexpr auto kVscaleModes = std::to_array<VscaleMode>(
        {VscaleMode::Fit,
         VscaleMode::Integer,
         VscaleMode::HalfStep,
         VscaleMode::QuarterStep,
         VscaleMode::ResolutionCoreAspect,
         VscaleMode::ResolutionDisplayAspect}
    );
    ConfigValues values_;
};

class ConfigBuilder {
    TASTY_SEAT_EXEMPT(component);

public:
    ConfigBuilder() : values_(std::make_unique<ConfigValues>()) {}

    explicit ConfigBuilder(const ConfigSnapshot& base)
        : values_(std::make_unique<ConfigValues>(base.values())) {}

    ConfigBuilder(const ConfigBuilder&) = delete;
    ConfigBuilder& operator=(const ConfigBuilder&) = delete;

    [[nodiscard]] ConfigValues& values() noexcept { return *values_; }

    [[nodiscard]] const ConfigValues& values() const noexcept { return *values_; }

    [[nodiscard]] ConfigSnapshot finish() const noexcept { return ConfigSnapshot{*values_}; }

private:
    std::unique_ptr<ConfigValues> values_;
};

[[nodiscard]] constexpr DirectVideo direct_video_resolved(const ConfigSnapshot& c) noexcept {
    return c.direct_video() == DirectVideo::On ? DirectVideo::On : DirectVideo::Off;
}

}
