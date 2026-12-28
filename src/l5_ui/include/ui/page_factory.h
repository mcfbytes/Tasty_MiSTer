// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/ordinal_rows.h"
#include "infra/seat.h"
#include "ui/build_env.h"
#include "ui/cheats_page.h"
#include "ui/page_home.h"
#include "ui/page_id.h"
#include "ui/place_facts.h"
#include "ui/root_arm.h"

namespace mister::app {
class CheatStore;
class IdentityLatch;
}

namespace mister::app::hd {
class HdPresence;
}

namespace mister::app::recents {
class RecentGames;
}

namespace mister::proto {
class ItemTable;
}

namespace mister::ui {

class CoreCellMirror;
struct CoreVerbs;
class HdFocusMemory;
class IHdPlan;
class MenuCoreBinding;
class MenuDiagnostics;
class NowPlaying;
class OsdStylePreference;
class Page;
class PageArg;
class PageStack;
class SavedBaseline;
class SettingsPort;
struct HdPlanInputs;
struct PageContext;

class PageFactory final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        const proto::ItemTable& items;
        const CoreCellMirror& mirror;
        app::CheatStore& cheats;
        const PageStack& stack;
        const MenuCoreBinding& binding;
        OsdStylePreference& style;
        const CoreVerbs& verbs;
        const NowPlaying& now_playing;
        const app::recents::RecentGames& recent_games;
        HdFocusMemory& hd_focus;
        SavedBaseline& baseline;
        const PageId& hd_classic;
        const proto::OsdMask& hd_mask;
        const app::hd::HdPresence& hd_presence;
        const bool& flat;
        const app::IdentityLatch& identity;
        MenuDiagnostics& diagnostics;
    };

    explicit PageFactory(const Wiring& w) noexcept : w_(w) {}

    std::unique_ptr<Page> make_page(PageId id, const PageArg& arg, PageContext& ctx);

    [[nodiscard]] BuildEnv build_env(proto::SubmenuNo page) const noexcept;

    [[nodiscard]] bool core_options_available() const;

    [[nodiscard]] bool root_arm_holds(RootArm arm) const;

    [[nodiscard]] bool hd_tree() const noexcept;

    [[nodiscard]] std::string_view browse_home() const noexcept;
    [[nodiscard]] app::RememberedStem file_stem() const noexcept;

private:
    using Builder = std::unique_ptr<Page> (PageFactory::*)(const PageArg&, PageContext&);

    std::unique_ptr<Page> build_confirm_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_select_ini_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_browser_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_cheats_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_system_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_about_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_misc_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_video_proc_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_script_run_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_fb_terminal_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_core_options_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_arcade_dip_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_core_settings_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_config_slots_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_joy_map_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_menu_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_core_settings_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_core_about_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_settings_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_controllers_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_display_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_about_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_media_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_slot_sheet_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_recent_games_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_text_entry_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_network_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_wifi_networks_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_wifi_saved_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_wifi_advanced_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_country_pick_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_bluetooth_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_bt_pair_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_bt_devices_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_settings_group_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_value_sheet_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_structured_value_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_background_sheet_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_status_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_status_pane_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_date_time_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_time_zone_pick_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_services_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_trial_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_settings_profile_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_serial_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_uart_mode_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_uart_baud_(const PageArg& arg, PageContext& ctx);

    std::unique_ptr<Page> build_choice_list_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_ini_list_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_mt32_usb_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_mt32pi_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_cheats_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_dips_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_config_slots_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_video_proc_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_table_settings_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_state_slots_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_choice_list_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_controller_devices_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_controller_device_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_controller_players_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_input_tester_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_define_wizard_(const PageArg& arg, PageContext& ctx);

    std::unique_ptr<Page> build_hd_reader_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_hd_script_pane_(const PageArg& arg, PageContext& ctx);

    std::unique_ptr<Page> build_kbd_remap_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_button_remap_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_gun_cal_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_advanced_list_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_advanced_edit_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_advanced_buttons_(const PageArg& arg, PageContext& ctx);
    std::unique_ptr<Page> build_advanced_capture_(const PageArg& arg, PageContext& ctx);

    struct BuilderRow {
        PageId id;
        Builder build;
    };

    static constexpr std::array<BuilderRow, static_cast<std::size_t>(PageId::kCount)> kBuilders{{
        {PageId::None, nullptr},
        {PageId::Info, nullptr},
        {PageId::Progress, nullptr},
        {PageId::Confirm, &PageFactory::build_confirm_},
        {PageId::Unlock, nullptr},
        {PageId::SelectIni, &PageFactory::build_select_ini_},
        {PageId::Browser, &PageFactory::build_browser_},
        {PageId::Recents, nullptr},
        {PageId::Cheats, &PageFactory::build_cheats_},
        {PageId::About, &PageFactory::build_about_},
        {PageId::System, &PageFactory::build_system_},
        {PageId::Common, nullptr},
        {PageId::Misc, &PageFactory::build_misc_},
        {PageId::VideoProc, &PageFactory::build_video_proc_},
        {PageId::Uart, &PageFactory::build_serial_},
        {PageId::UartMode, &PageFactory::build_uart_mode_},
        {PageId::UartBaud, &PageFactory::build_uart_baud_},
        {PageId::ScriptRun, &PageFactory::build_script_run_},
        {PageId::FbTerminal, &PageFactory::build_fb_terminal_},
        {PageId::CoreOptions, &PageFactory::build_core_options_},
        {PageId::ArcadeDip, &PageFactory::build_arcade_dip_},
        {PageId::CoreSettings, &PageFactory::build_core_settings_},
        {PageId::ConfigSlots, &PageFactory::build_config_slots_},
        {PageId::JoyMap, &PageFactory::build_joy_map_},
        {PageId::KbdMap, &PageFactory::build_kbd_remap_},
        {PageId::LightGunCal, &PageFactory::build_gun_cal_},
        {PageId::AdvancedMapList, &PageFactory::build_advanced_list_},
        {PageId::AdvancedMapEdit, &PageFactory::build_advanced_edit_},
        {PageId::AdvancedMapButtons, &PageFactory::build_advanced_buttons_},
        {PageId::AdvancedMapCapture, &PageFactory::build_advanced_capture_},
        {PageId::Mt32Pi, &PageFactory::build_mt32pi_},
        {PageId::HdMenu, &PageFactory::build_hd_menu_},
        {PageId::HdCoreSettings, &PageFactory::build_hd_core_settings_},
        {PageId::HdCoreAbout, &PageFactory::build_hd_core_about_},
        {PageId::HdSettings, &PageFactory::build_hd_settings_},
        {PageId::HdControllers, &PageFactory::build_hd_controllers_},
        {PageId::HdDisplay, &PageFactory::build_hd_display_},
        {PageId::HdAbout, &PageFactory::build_hd_about_},
        {PageId::HdMedia, &PageFactory::build_hd_media_},
        {PageId::HdSlotSheet, &PageFactory::build_hd_slot_sheet_},
        {PageId::HdRecentGames, &PageFactory::build_hd_recent_games_},
        {PageId::TextEntry, &PageFactory::build_text_entry_},
        {PageId::Network, &PageFactory::build_network_},
        {PageId::WifiNetworks, &PageFactory::build_wifi_networks_},
        {PageId::WifiSaved, &PageFactory::build_wifi_saved_},
        {PageId::WifiAdvanced, &PageFactory::build_wifi_advanced_},
        {PageId::CountryPick, &PageFactory::build_country_pick_},
        {PageId::Bluetooth, &PageFactory::build_bluetooth_},
        {PageId::BtPair, &PageFactory::build_bt_pair_},
        {PageId::BtDevices, &PageFactory::build_bt_devices_},
        {PageId::Indicators, nullptr},
        {PageId::MountRefusal, nullptr},
        {PageId::HdSettingsGroup, &PageFactory::build_settings_group_},
        {PageId::HdValueSheet, &PageFactory::build_value_sheet_},
        {PageId::HdStructuredValue, &PageFactory::build_structured_value_},
        {PageId::HdBackgroundSheet, &PageFactory::build_background_sheet_},
        {PageId::HdStatus, &PageFactory::build_status_},
        {PageId::HdStatusPane, &PageFactory::build_status_pane_},
        {PageId::HdDateTime, &PageFactory::build_date_time_},
        {PageId::HdTimeZonePick, &PageFactory::build_time_zone_pick_},
        {PageId::HdServices, &PageFactory::build_services_},
        {PageId::HdTrial, &PageFactory::build_trial_},
        {PageId::HdSettingsProfile, &PageFactory::build_settings_profile_},
        {PageId::Rescue, nullptr},
        {PageId::HdCheats, &PageFactory::build_hd_cheats_},
        {PageId::HdDips, &PageFactory::build_hd_dips_},
        {PageId::HdConfigSlots, &PageFactory::build_hd_config_slots_},
        {PageId::HdVideoProc, &PageFactory::build_hd_video_proc_},
        {PageId::HdTableSettings, &PageFactory::build_hd_table_settings_},
        {PageId::HdStateSlots, &PageFactory::build_hd_state_slots_},
        {PageId::HdChoiceList, &PageFactory::build_hd_choice_list_},
        {PageId::HdControllerDevices, &PageFactory::build_hd_controller_devices_},
        {PageId::HdControllerDevice, &PageFactory::build_hd_controller_device_},
        {PageId::HdControllerPlayers, &PageFactory::build_hd_controller_players_},
        {PageId::HdInputTester, &PageFactory::build_hd_input_tester_},
        {PageId::HdDefineWizard, &PageFactory::build_hd_define_wizard_},
        {PageId::HdReader, &PageFactory::build_hd_reader_},
        {PageId::HdScriptPane, &PageFactory::build_hd_script_pane_},
        {PageId::ButtonRemap, &PageFactory::build_button_remap_},
        {PageId::UsbWait, nullptr},
        {PageId::ChoiceList, &PageFactory::build_choice_list_},
        {PageId::IniList, &PageFactory::build_ini_list_},
        {PageId::Mt32Usb, &PageFactory::build_mt32_usb_},
    }};

public:
    static constexpr bool builders_keyed() noexcept {
        constexpr std::size_t kPages = static_cast<std::size_t>(PageId::kCount);
        return infra::rows_are_ordinal<kPages>(kBuilders, &BuilderRow::id);
    }

    static constexpr bool builders_match_home() noexcept {
        for (std::size_t i = 0; i < kPageHome.size(); ++i) {
            if ((kBuilders[i].build != nullptr) != (kPageHome[i].builder == PageBuilder::MakePage))
                return false;
        }
        return true;
    }

private:
    std::unique_ptr<Page> make_core_options_page_(proto::SubmenuNo page, PageContext& ctx);
    std::unique_ptr<Page> make_core_settings_page_(proto::SubmenuNo page);
    std::unique_ptr<Page> make_hd_list_(std::unique_ptr<IHdPlan> plan, const PageArg& arg);
    [[nodiscard]] HdPlanInputs plan_inputs_(PageContext& ctx, const PageArg& arg);

    [[nodiscard]] std::optional<std::string> running_manual_(const PageContext& ctx) const;

    [[nodiscard]] PlaceFacts place_facts_(const PageContext& ctx) const noexcept;

    Wiring w_;

    infra::OptRef<SettingsPort> settings_{};
    CheatCursor cheat_cursor_{};
};

static_assert(
    PageFactory::builders_keyed(),
    "the builder table is not one row per PageId, in PageId order"
);
static_assert(
    PageFactory::builders_match_home(),
    "the builder table and kPageHome disagree: a page added to one and not the "
    "other must not compile"
);

}
