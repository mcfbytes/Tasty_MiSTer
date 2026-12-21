// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/ordinal_rows.h"
#include "infra/seat.h"
#include "ui/build_env.h"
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
    using Builder = std::unique_ptr<Page> (*)(PageFactory&, const PageArg&, PageContext&);

    static std::unique_ptr<Page> build_confirm_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_select_ini_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_browser_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_cheats_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_system_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_misc_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_video_proc_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_script_run_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_fb_terminal_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_core_options_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_arcade_dip_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_core_settings_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_config_slots_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_joy_map_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_menu_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_core_settings_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_core_about_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_settings_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_controllers_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_display_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_about_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_media_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_slot_sheet_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_recent_games_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_text_entry_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_network_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_wifi_networks_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_wifi_saved_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_wifi_advanced_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_country_pick_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_bluetooth_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_bt_pair_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_bt_devices_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_settings_group_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_value_sheet_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_structured_value_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_background_sheet_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_status_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_status_pane_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_date_time_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_time_zone_pick_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_services_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_trial_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_settings_profile_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_serial_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_mt32pi_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_cheats_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_dips_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_config_slots_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_video_proc_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_table_settings_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_state_slots_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_choice_list_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_controller_devices_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_controller_device_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_controller_players_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_input_tester_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_define_wizard_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );

    static std::unique_ptr<Page> build_hd_reader_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_hd_script_pane_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );

    static std::unique_ptr<Page> build_kbd_remap_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_gun_cal_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_advanced_list_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_advanced_edit_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_advanced_buttons_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );
    static std::unique_ptr<Page> build_advanced_capture_(
        PageFactory& self,
        const PageArg& arg,
        PageContext& ctx
    );

    struct BuilderRow {
        PageId id;
        Builder build;
    };

    static constexpr std::array<BuilderRow, static_cast<std::size_t>(PageId::kCount)> kBuilders{{
        {PageId::None, nullptr},
        {PageId::Info, nullptr},
        {PageId::Progress, nullptr},
        {PageId::Confirm, &build_confirm_},
        {PageId::Unlock, nullptr},
        {PageId::SelectIni, &build_select_ini_},
        {PageId::Browser, &build_browser_},
        {PageId::Recents, nullptr},
        {PageId::Cheats, &build_cheats_},
        {PageId::About, nullptr},
        {PageId::System, &build_system_},
        {PageId::Common, nullptr},
        {PageId::Misc, &build_misc_},
        {PageId::VideoProc, &build_video_proc_},
        {PageId::Uart, &build_serial_},
        {PageId::UartMode, nullptr},
        {PageId::UartBaud, nullptr},
        {PageId::ScriptRun, &build_script_run_},
        {PageId::FbTerminal, &build_fb_terminal_},
        {PageId::CoreOptions, &build_core_options_},
        {PageId::ArcadeDip, &build_arcade_dip_},
        {PageId::CoreSettings, &build_core_settings_},
        {PageId::ConfigSlots, &build_config_slots_},
        {PageId::JoyMap, &build_joy_map_},
        {PageId::KbdMap, &build_kbd_remap_},
        {PageId::LightGunCal, &build_gun_cal_},
        {PageId::AdvancedMapList, &build_advanced_list_},
        {PageId::AdvancedMapEdit, &build_advanced_edit_},
        {PageId::AdvancedMapButtons, &build_advanced_buttons_},
        {PageId::AdvancedMapCapture, &build_advanced_capture_},
        {PageId::Mt32Pi, &build_mt32pi_},
        {PageId::HdMenu, &build_hd_menu_},
        {PageId::HdCoreSettings, &build_hd_core_settings_},
        {PageId::HdCoreAbout, &build_hd_core_about_},
        {PageId::HdSettings, &build_hd_settings_},
        {PageId::HdControllers, &build_hd_controllers_},
        {PageId::HdDisplay, &build_hd_display_},
        {PageId::HdAbout, &build_hd_about_},
        {PageId::HdMedia, &build_hd_media_},
        {PageId::HdSlotSheet, &build_hd_slot_sheet_},
        {PageId::HdRecentGames, &build_hd_recent_games_},
        {PageId::TextEntry, &build_text_entry_},
        {PageId::Network, &build_network_},
        {PageId::WifiNetworks, &build_wifi_networks_},
        {PageId::WifiSaved, &build_wifi_saved_},
        {PageId::WifiAdvanced, &build_wifi_advanced_},
        {PageId::CountryPick, &build_country_pick_},
        {PageId::Bluetooth, &build_bluetooth_},
        {PageId::BtPair, &build_bt_pair_},
        {PageId::BtDevices, &build_bt_devices_},
        {PageId::Indicators, nullptr},
        {PageId::MountRefusal, nullptr},
        {PageId::HdSettingsGroup, &build_settings_group_},
        {PageId::HdValueSheet, &build_value_sheet_},
        {PageId::HdStructuredValue, &build_structured_value_},
        {PageId::HdBackgroundSheet, &build_background_sheet_},
        {PageId::HdStatus, &build_status_},
        {PageId::HdStatusPane, &build_status_pane_},
        {PageId::HdDateTime, &build_date_time_},
        {PageId::HdTimeZonePick, &build_time_zone_pick_},
        {PageId::HdServices, &build_services_},
        {PageId::HdTrial, &build_trial_},
        {PageId::HdSettingsProfile, &build_settings_profile_},
        {PageId::Rescue, nullptr},
        {PageId::HdCheats, &build_hd_cheats_},
        {PageId::HdDips, &build_hd_dips_},
        {PageId::HdConfigSlots, &build_hd_config_slots_},
        {PageId::HdVideoProc, &build_hd_video_proc_},
        {PageId::HdTableSettings, &build_hd_table_settings_},
        {PageId::HdStateSlots, &build_hd_state_slots_},
        {PageId::HdChoiceList, &build_hd_choice_list_},
        {PageId::HdControllerDevices, &build_hd_controller_devices_},
        {PageId::HdControllerDevice, &build_hd_controller_device_},
        {PageId::HdControllerPlayers, &build_hd_controller_players_},
        {PageId::HdInputTester, &build_hd_input_tester_},
        {PageId::HdDefineWizard, &build_hd_define_wizard_},
        {PageId::HdReader, &build_hd_reader_},
        {PageId::HdScriptPane, &build_hd_script_pane_},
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
    std::unique_ptr<Page> make_core_options_page_(proto::SubmenuNo page);
    std::unique_ptr<Page> make_core_settings_page_(proto::SubmenuNo page);
    std::unique_ptr<Page> make_hd_list_(std::unique_ptr<IHdPlan> plan, const PageArg& arg);
    [[nodiscard]] HdPlanInputs plan_inputs_(PageContext& ctx, const PageArg& arg);

    [[nodiscard]] PlaceFacts place_facts_(const PageContext& ctx) const noexcept;

    Wiring w_;

    infra::OptRef<SettingsPort> settings_{};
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
