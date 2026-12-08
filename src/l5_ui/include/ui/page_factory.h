// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/build_env.h"
#include "ui/page_home.h"
#include "ui/page_id.h"
#include "ui/root_arm.h"

namespace mister::app {
class CheatStore;
class IdentityLatch;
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

inline constexpr proto::OsdMask kMt32Present{1};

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
        const bool& hd_root;
        const bool& flat;
        const app::IdentityLatch& identity;
        MenuDiagnostics& diagnostics;
    };

    explicit PageFactory(const Wiring& w) noexcept : w_(w) {}

    std::unique_ptr<Page> make_page(PageId id, const PageArg& arg, PageContext& ctx);

    [[nodiscard]] BuildEnv build_env(proto::SubmenuNo page) const noexcept;

    [[nodiscard]] bool core_options_available() const;

    [[nodiscard]] bool root_arm_holds(RootArm arm, bool hd_allowed, bool hd_root) const;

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

    static constexpr std::array<Builder, static_cast<std::size_t>(PageId::kCount)> kBuilders{{
        nullptr,
        nullptr,
        nullptr,
        &build_confirm_,
        nullptr,
        &build_select_ini_,
        &build_browser_,
        nullptr,
        &build_cheats_,
        nullptr,
        &build_system_,
        nullptr,
        &build_misc_,
        &build_video_proc_,
        nullptr,
        nullptr,
        nullptr,
        &build_script_run_,
        &build_fb_terminal_,
        &build_core_options_,
        &build_arcade_dip_,
        &build_core_settings_,
        &build_config_slots_,
        &build_joy_map_,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        &build_hd_menu_,
        &build_hd_core_settings_,
        &build_hd_core_about_,
        &build_hd_settings_,
        &build_hd_controllers_,
        &build_hd_display_,
        &build_hd_about_,
        &build_hd_media_,
        &build_hd_slot_sheet_,
        &build_hd_recent_games_,
        &build_text_entry_,
        &build_network_,
        &build_wifi_networks_,
        &build_wifi_saved_,
        &build_wifi_advanced_,
        &build_country_pick_,
        &build_bluetooth_,
        &build_bt_pair_,
        &build_bt_devices_,
        nullptr,
        nullptr,
        &build_settings_group_,
        &build_value_sheet_,
        &build_structured_value_,
        &build_background_sheet_,
    }};

public:
    static constexpr bool builders_match_home() noexcept {
        for (std::size_t i = 0; i < kPageHome.size(); ++i) {
            if ((kBuilders[i] != nullptr) != (kPageHome[i].builder == PageBuilder::MakePage))
                return false;
        }
        return true;
    }

private:
    std::unique_ptr<Page> make_core_options_page_(proto::SubmenuNo page);
    std::unique_ptr<Page> make_core_settings_page_(proto::SubmenuNo page);
    std::unique_ptr<Page> make_hd_list_(std::unique_ptr<IHdPlan> plan, const PageArg& arg);
    [[nodiscard]] HdPlanInputs plan_inputs_(PageContext& ctx, const PageArg& arg);

    Wiring w_;

    infra::OptRef<SettingsPort> settings_{};
};

static_assert(
    PageFactory::builders_match_home(),
    "the builder table and kPageHome disagree: a page added to one and not the "
    "other must not compile"
);

}
