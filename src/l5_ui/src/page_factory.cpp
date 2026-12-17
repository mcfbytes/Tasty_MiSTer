// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/page_factory.h"

#include <iterator>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

#include "app/hd/hd_presence.h"
#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "infra/message_sum.h"
#include "proto/conf_str.h"

#include "ui/bluetooth_plan.h"
#include "ui/browser_launch.h"
#include "ui/browser_page.h"
#include "ui/confirm_launch.h"
#include "ui/text_entry_launch.h"
#include "ui/bt_devices_plan.h"
#include "ui/bt_pair_plan.h"
#include "ui/cheats_page.h"
#include "ui/config_slots_page.h"
#include "ui/confirm_page.h"
#include "ui/core_cell_mirror.h"
#include "ui/core_options_page.h"
#include "ui/core_port.h"
#include "ui/core_settings_page.h"
#include "ui/core_verbs.h"
#include "ui/country_pick_plan.h"
#include "ui/dips_page.h"
#include "ui/fb_terminal_page.h"
#include "ui/hd_about_plan.h"
#include "ui/hd_cheats_plan.h"
#include "ui/hd_choice_list_plan.h"
#include "ui/hd_config_slots_plan.h"
#include "ui/hd_dips_plan.h"
#include "ui/hd_mt32pi_plan.h"
#include "ui/hd_serial_plan.h"
#include "ui/hd_state_slots_plan.h"
#include "ui/hd_table_options_plan.h"
#include "ui/hd_video_proc_plan.h"
#include "ui/hd_controllers_plan.h"
#include "ui/controller_port.h"
#include "ui/hd_define_wizard_page.h"
#include "ui/hd_reader_plan.h"
#include "ui/hd_script_pane_plan.h"
#include "ui/hd_device_plan.h"
#include "ui/device_faces.h"
#include "ui/hd_devices_plan.h"
#include "ui/hd_input_tester_page.h"
#include "ui/hd_players_plan.h"
#include "ui/hd_core_about_plan.h"
#include "ui/hd_date_time_plan.h"
#include "ui/hd_display_plan.h"
#include "ui/hd_focus_memory.h"
#include "ui/hd_home_plan.h"
#include "ui/hd_label.h"
#include "ui/hd_list_page.h"
#include "ui/hd_media_plan.h"
#include "ui/hd_options_view.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_recent_games_plan.h"
#include "ui/hd_root_plan.h"
#include "ui/hd_services_plan.h"
#include "ui/settings/hd_settings_profile_plan.h"
#include "ui/settings/hd_trial_plan.h"
#include "ui/hd_settings_plan.h"
#include "ui/settings/settings_plan.h"
#include "ui/settings/settings_port.h"
#include "ui/settings/front_end_bg_sheet_plan.h"
#include "ui/settings/structured_value_plan.h"
#include "ui/settings/value_sheet_plan.h"
#include "ui/hd_slot_sheet_plan.h"
#include "ui/status_panes/status_pane_factory.h"
#include "ui/hd_status_plan.h"
#include "ui/hd_time_zone_plan.h"
#include "ui/joymap_page.h"
#include "ui/menu_core_binding.h"
#include "ui/menu_diagnostics.h"
#include "ui/misc_page.h"
#include "ui/network_plan.h"
#include "ui/now_playing.h"
#include "ui/options_model.h"
#include "ui/osd_style_preference.h"
#include "ui/page_context.h"
#include "ui/page_stack.h"
#include "ui/saved_baseline.h"
#include "ui/reader_launch.h"
#include "ui/script_launch.h"
#include "ui/settings/help_docs_row.h"
#include "ui/script_run_page.h"
#include "ui/select_ini_page.h"
#include "ui/status_view.h"
#include "ui/system_page.h"
#include "ui/system_facts.h"
#include "ui/text_entry_page.h"
#include "ui/text_entry_request.h"
#include "ui/video_proc_page.h"
#include "ui/wifi_advanced_plan.h"
#include "ui/wifi_networks_plan.h"
#include "ui/wifi_saved_plan.h"

namespace mister::ui {

namespace {

std::optional<std::string_view> declared_title(
    const proto::ItemTable& items,
    proto::SubmenuNo page
) {
    for (const proto::Item& it : items.items()) {
        if (it.declares_page && it.declared_page == page)
            return items.subfield(it, 1);
    }
    return std::nullopt;
}

std::optional<std::string> running_manual(
    const PageContext& ctx,
    const NowPlaying& now,
    const app::IdentityLatch& identity
) {
    if (!ctx.storage || !now.game_loaded())
        return std::nullopt;
    const std::optional<app::SessionIdentity> cid = identity.copy();
    if (!cid)
        return std::nullopt;
    return game_manual_of(
        *ctx.storage,
        {.core = app::home_name(*cid), .path = now.last().path.view()}
    );
}

}

std::unique_ptr<Page> PageFactory::make_page(PageId id, const PageArg& arg, PageContext& ctx) {
    settings_ = ctx.settings;
    const std::size_t slot = infra::ordinal(id);

    if (slot >= kPageHome.size() || kPageHome[slot].builder != PageBuilder::MakePage) {
        w_.diagnostics.refuse_root_arm();
        return nullptr;
    }
    if (!arg.fits(page_takes(id))) {
        w_.diagnostics.refuse_root_arm();
        return nullptr;
    }
    std::unique_ptr<Page> p = kBuilders[slot](*this, arg, ctx);

    if (p == nullptr)
        w_.diagnostics.refuse_root_arm();
    return p;
}

std::unique_ptr<Page> PageFactory::build_select_ini_(
    PageFactory&,
    const PageArg&,
    PageContext& ctx
) {
    return std::make_unique<SelectIniPage>(ctx.ini);
}

std::unique_ptr<Page> PageFactory::build_misc_(PageFactory&, const PageArg&, PageContext& ctx) {
    return std::make_unique<MiscPage>(ctx.ini);
}

std::unique_ptr<Page> PageFactory::build_video_proc_(
    PageFactory& self,
    const PageArg&,
    PageContext&
) {
    return std::make_unique<VideoProcPage>(self.hd_tree() ? OsdTree::Hd : OsdTree::Classic);
}

std::unique_ptr<Page> PageFactory::build_system_(
    PageFactory& self,
    const PageArg&,
    PageContext& ctx
) {

    SessionFacts session = ctx.session;
    session.tree = self.hd_tree() ? OsdTree::Hd : OsdTree::Classic;
    return make_system_page(ctx.sys, session, infra::OptRef<OsdStylePreference>{self.w_.style});
}

std::unique_ptr<Page> PageFactory::build_browser_(
    PageFactory& self,
    const PageArg&,
    PageContext& ctx
) {

    if (!ctx.launches.browser || !ctx.storage)
        return nullptr;
    std::optional<BrowserSession::Request> req = ctx.launches.browser->take();
    if (!req)
        return nullptr;
    const auto parent = self.w_.stack.top();
    const RowCount h = parent ? parent->osd_height() : kFullOsdRows;
    return std::make_unique<BrowserPage>(
        *ctx.storage,
        static_cast<BrowserSession::Request&&>(*req),
        h,
        ctx.clock
    );
}

std::unique_ptr<Page> PageFactory::build_script_run_(
    PageFactory&,
    const PageArg&,
    PageContext& ctx
) {
    if (!ctx.launches.script)
        return nullptr;
    std::optional<ScriptLaunch::Request> armed = ctx.launches.script->take();
    if (!armed)
        return nullptr;
    return std::make_unique<ScriptRunPage>(static_cast<ScriptLaunch::Request&&>(*armed));
}

std::unique_ptr<Page> PageFactory::build_fb_terminal_(
    PageFactory&,
    const PageArg&,
    PageContext& ctx
) {

    if (!ctx.launches.script)
        return nullptr;
    std::optional<ScriptLaunch::Request> armed = ctx.launches.script->take();
    if (!armed)
        return nullptr;
    return std::make_unique<FbTerminalPage>(
        static_cast<ScriptLaunch::Request&&>(*armed),
        ctx.terminal
    );
}

std::unique_ptr<Page> PageFactory::build_cheats_(PageFactory& self, const PageArg&, PageContext&) {

    if (self.w_.cheats.count() == 0)
        return nullptr;
    return std::make_unique<CheatsPage>(self.w_.cheats);
}

std::unique_ptr<Page> PageFactory::build_core_options_(
    PageFactory& self,
    const PageArg& arg,
    PageContext&
) {
    return self.make_core_options_page_(*arg.submenu_or_root());
}

std::unique_ptr<Page> PageFactory::build_core_settings_(
    PageFactory& self,
    const PageArg& arg,
    PageContext&
) {
    return self.make_core_settings_page_(*arg.submenu_or_root());
}

std::unique_ptr<Page> PageFactory::build_config_slots_(
    PageFactory& self,
    const PageArg& arg,
    PageContext&
) {
    if (self.w_.mirror.config_slot_table().count == cores::ConfigSlotCount{})
        return nullptr;
    return std::make_unique<ConfigSlotsPage>(
        self.w_.mirror.config_slot_table(),
        *arg.slots_mode(),
        self.w_.mirror.conf_gen()
    );
}

std::unique_ptr<Page> PageFactory::build_arcade_dip_(
    PageFactory& self,
    const PageArg&,
    PageContext&
) {

    if (self.w_.mirror.dip_table().labels.count.empty())
        return nullptr;
    return std::make_unique<DipsPage>(self.w_.mirror.dip_table());
}

std::unique_ptr<Page> PageFactory::build_joy_map_(
    PageFactory& self,
    const PageArg&,
    PageContext& ctx
) {

    if (!ctx.joymap || !ctx.writes)
        return nullptr;
    JoyMapPage::Spec spec{};
    spec.ends = ctx.joymap;
    spec.writes = ctx.writes;
    spec.front_end = self.w_.binding.front_end();
    if (ctx.identity) {
        const std::optional<app::SessionIdentity> cid = ctx.identity->copy();
        if (cid) {
            spec.front_end = cid->policy().front_end;
            spec.core = std::string(cid->core.view());
            spec.j_names = std::string(cid->j_names.view());
        }
    }
    return std::make_unique<JoyMapPage>(static_cast<JoyMapPage::Spec&&>(spec));
}

std::unique_ptr<Page> PageFactory::build_confirm_(PageFactory&, const PageArg&, PageContext& ctx) {
    if (!ctx.launches.confirm)
        return nullptr;
    std::optional<ConfirmPage::Spec> spec = ctx.launches.confirm->take();
    if (!spec)
        return nullptr;
    return std::make_unique<ConfirmPage>(*spec);
}

std::unique_ptr<Page> PageFactory::build_text_entry_(
    PageFactory&,
    const PageArg&,
    PageContext& ctx
) {
    std::optional<TextEntryRequest> request;
    if (ctx.launches.entry)
        request = ctx.launches.entry->take();
    if (!request)
        return nullptr;
    return std::make_unique<TextEntryPage>(*request);
}

std::unique_ptr<Page> PageFactory::build_hd_menu_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {

    if (self.w_.binding.front_end())
        return self.make_hd_list_(std::make_unique<HdHomePlan>(self.plan_inputs_(ctx, arg)), arg);
    return self.make_hd_list_(std::make_unique<HdRootPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_core_settings_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const proto::SubmenuNo page = *arg.submenu_or_root();
    std::string title{"Core settings"};
    if (page != proto::kRootSubmenu) {
        const std::optional<std::string_view> declared = declared_title(self.w_.items, page);
        title = declared ? hd_label(*declared) : std::string{};
    }
    BuildEnv env = self.build_env(page);

    const std::optional<std::string> manual = running_manual(
        ctx,
        self.w_.now_playing,
        self.w_.identity
    );
    if (manual && env.manual.assign(*manual))
        env.manual_available = true;

    self.w_.baseline.take(self.w_.items, self.w_.mirror.status_words());
    const HdOptionsView::Spec hd{
        .slots = env.slots,
        .verbs = self.w_.verbs,
        .facts = self.place_facts_(ctx),
        .memory = self.w_.hd_focus,
        .baseline = self.w_.baseline,
        .offers_overrides = !self.w_.binding.front_end(),
        .mirror = infra::OptRef<const CoreCellMirror>{self.w_.mirror},
        .manual = env.manual,
    };
    auto p = std::make_unique<CoreOptionsPage>(
        self.w_.items,
        env,
        title,
        infra::OptRef<const StatusView>{self.w_.mirror.status_words()},
        hd
    );
    if (p->model().empty_page() || p->empty())
        return nullptr;
    return p;
}

std::unique_ptr<Page> PageFactory::build_hd_core_about_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdCoreAboutPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_settings_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdSettingsPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_controllers_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(
        std::make_unique<HdControllersPlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_hd_display_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdDisplayPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_about_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdAboutPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_media_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdMediaPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_slot_sheet_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdSlotSheetPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_recent_games_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(
        std::make_unique<HdRecentGamesPlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_network_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<NetworkPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_wifi_networks_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<WifiNetworksPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_wifi_saved_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<WifiSavedPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_wifi_advanced_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<WifiAdvancedPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_country_pick_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<CountryPickPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_bluetooth_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<BluetoothPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_bt_pair_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<BtPairPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_bt_devices_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<BtDevicesPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::make_core_options_page_(proto::SubmenuNo page) {
    std::string_view title = w_.items.core_name();
    if (page != proto::kRootSubmenu)
        title = declared_title(w_.items, page).value_or(title);
    auto p = std::make_unique<CoreOptionsPage>(
        w_.items,
        build_env(page),
        title,
        infra::OptRef<const StatusView>{w_.mirror.status_words()}
    );

    if (p->model().empty_page())
        return nullptr;
    return p;
}

std::unique_ptr<Page> PageFactory::make_core_settings_page_(proto::SubmenuNo page) {
    if (w_.mirror.option_table().count == 0 || !w_.mirror.option_table().holds_page(page))
        return nullptr;
    CoreSettingsPage::Spec spec{w_.mirror.option_table()};
    spec.page = page;

    const std::optional<std::string_view> declared = w_.mirror.option_table().title(page);
    spec.title = declared
        ? std::string(*declared)
        : (page == proto::kRootSubmenu ? std::string(w_.items.core_name()) : std::string{});
    spec.mt32_available = w_.hd_mask.intersects(kMt32Present);

    const BuildEnv env = build_env(page);
    spec.custom_aspect_ratio[0] = env.custom_aspect_ratio[0];
    spec.custom_aspect_ratio[1] = env.custom_aspect_ratio[1];
    spec.conf_gen = env.conf_gen;
    auto p = std::make_unique<CoreSettingsPage>(static_cast<CoreSettingsPage::Spec&&>(spec));
    if (p->empty_page())
        return nullptr;
    return p;
}

std::unique_ptr<Page> PageFactory::build_settings_group_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<SettingQuery> query = arg.settings_query();
    if (!query)
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<SettingsPlan>(self.plan_inputs_(ctx, arg), *query),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_value_sheet_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<svc::SettingId> id = arg.setting();
    if (!id)
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<ValueSheetPlan>(self.plan_inputs_(ctx, arg), *id),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_structured_value_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<svc::SettingId> id = arg.setting();
    if (!id)
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<StructuredValuePlan>(self.plan_inputs_(ctx, arg), *id),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_background_sheet_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(
        std::make_unique<FrontEndBgSheetPlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_status_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdStatusPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_status_pane_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<StatusPane> pane = arg.pane();
    if (!pane)
        return nullptr;
    std::unique_ptr<IHdPlan> plan = make_status_pane(self.plan_inputs_(ctx, arg), *pane);
    if (!plan)
        return nullptr;
    return self.make_hd_list_(std::move(plan), arg);
}

std::unique_ptr<Page> PageFactory::build_date_time_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdDateTimePlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_time_zone_pick_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdTimeZonePlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_services_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdServicesPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_trial_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<svc::SettingId> id = arg.setting();
    if (!id)
        return nullptr;
    return self.make_hd_list_(std::make_unique<HdTrialPlan>(self.plan_inputs_(ctx, arg), *id), arg);
}

std::unique_ptr<Page> PageFactory::build_settings_profile_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(
        std::make_unique<HdSettingsProfilePlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_serial_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdSerialPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_mt32pi_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdMt32PiPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_cheats_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdCheatsPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_dips_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdDipsPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_video_proc_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdVideoProcPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_table_settings_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(
        std::make_unique<HdTableOptionsPlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_hd_choice_list_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdChoiceListPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_controller_devices_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdDevicesPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_controller_device_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdDevicePlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_controller_players_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    return self.make_hd_list_(std::make_unique<HdPlayersPlan>(self.plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_hd_input_tester_(
    PageFactory&,
    const PageArg& arg,
    PageContext& ctx
) {
    HdInputTesterPage::Spec spec{
        .port = ctx.controllers,
        .device = arg.device().value_or(svc::KeyHash{})
    };
    const app::input::DeviceRoster* roster = controller_roster(ctx);
    const infra::OptRef<const app::input::RosterEntry> entry = roster
        ? roster->find(spec.device)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (entry && ctx.settings) {
        const std::optional<svc::SettingNumber> radius = device_deadzone(*ctx.settings, *entry);
        const std::optional<std::uint8_t> byte = radius ? radius->byte() : std::nullopt;
        if (const std::optional<svc::Deadzone> dz = byte ? svc::Deadzone::of(*byte) : std::nullopt)
            spec.deadzone = *dz;
    }
    return std::make_unique<HdInputTesterPage>(spec);
}

std::unique_ptr<Page> PageFactory::build_hd_define_wizard_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.controllers)
        return nullptr;
    HdDefineWizardPage::Spec spec{};
    spec.port = ctx.controllers;
    spec.writes = ctx.writes;
    spec.settings = ctx.settings;
    bool front_end = self.w_.binding.front_end();
    if (ctx.identity) {
        const std::optional<app::SessionIdentity> cid = ctx.identity->copy();
        if (cid) {
            front_end = cid->policy().front_end;
            spec.core = std::string(cid->core.view());
            spec.j_names = std::string(cid->j_names.view());
        }
    }
    spec.first = front_end ? DefineSession::Pass::System : DefineSession::Pass::Core;
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (device.is_bound())
        spec.only = device;
    return std::make_unique<HdDefineWizardPage>(std::move(spec));
}

std::unique_ptr<Page> PageFactory::build_hd_reader_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.launches.reader)
        return nullptr;
    std::optional<ReaderLaunch::Request> armed = ctx.launches.reader->take();
    if (!armed)
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<HdReaderPlan>(self.plan_inputs_(ctx, arg), std::move(*armed)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_hd_script_pane_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.launches.script)
        return nullptr;
    std::optional<ScriptLaunch::Request> armed = ctx.launches.script->take();
    if (!armed)
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<HdScriptPanePlan>(self.plan_inputs_(ctx, arg), std::move(*armed)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_hd_config_slots_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<ConfigSlotsMode> mode = arg.slots_mode();
    if (!mode)
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<HdConfigSlotsPlan>(self.plan_inputs_(ctx, arg), *mode),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_hd_state_slots_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<ConfigSlotsMode> mode = arg.slots_mode();
    if (!mode)
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<HdStateSlotsPlan>(self.plan_inputs_(ctx, arg), *mode),
        arg
    );
}

HdPlanInputs PageFactory::plan_inputs_(PageContext& ctx, const PageArg& arg) {
    return HdPlanInputs{
        .ctx = ctx,
        .style = w_.style,
        .items = w_.items,
        .status = w_.mirror.status_words(),
        .verbs = w_.verbs,
        .now_playing = w_.now_playing,
        .recent_games = w_.recent_games,
        .env = build_env(proto::kRootSubmenu),
        .arg = arg,
        .classic = w_.hd_classic,
        .front_end = w_.binding.front_end(),
        .mirror = infra::OptRef<const CoreCellMirror>{w_.mirror},
        .facts = place_facts_(ctx),
    };
}

PlaceFacts PageFactory::place_facts_(const PageContext& ctx) const noexcept {
    return PlaceFacts{
        .savestate_declared = w_.mirror.savestate_declared(),
        .savestate_live = ctx.core && ctx.core->savestate_live()
    };
}

std::unique_ptr<Page> PageFactory::make_hd_list_(
    std::unique_ptr<IHdPlan> plan,
    const PageArg& arg
) {
    auto p = std::make_unique<HdListPage>(std::move(plan), arg, w_.hd_focus);

    if (p->empty())
        return nullptr;
    return p;
}

BuildEnv PageFactory::build_env(proto::SubmenuNo page) const noexcept {
    BuildEnv env;

    env.hdmask = w_.hd_mask;
    env.page = page;
    env.flat = w_.flat;

    env.core_dir = w_.binding.front_end() ? std::string_view{} : browse_home();
    env.file_stem = w_.binding.front_end() ? app::RememberedStem{} : file_stem();

    {
        const std::optional<app::SessionIdentity> cid = w_.identity.copy();
        if (cid) {
            if (!cid->policy().cue_browse_dir.empty())
                env.cue_dir = cid->policy().cue_browse_dir;

            constexpr std::size_t kSlotsInAByte = std::numeric_limits<std::uint8_t>::max();
            env.slots = cid->slots.first(std::min(cid->slots.size(), kSlotsInAByte));
            env.image_no_zip = cid->policy().image_rows_no_zip;
        }
    }

    env.cheats_available = w_.cheats.count() != 0;
    env.manual_available = false;
    env.dip_count = w_.mirror.dip_table().labels.count;
    env.conf_gen = w_.mirror.conf_gen();

    if (settings_) {
        const auto pairs = settings_->config().custom_aspect_ratios();
        for (std::size_t i = 0; i < std::size(env.custom_aspect_ratio); ++i)
            env.custom_aspect_ratio[i] = pairs[i];
    }
    return env;
}

bool PageFactory::core_options_available() const {
    OptionsModel probe;
    probe.build(w_.items, build_env(proto::kRootSubmenu));
    return !probe.selectable_count().empty() && !probe.empty_page();
}

bool PageFactory::root_arm_holds(RootArm arm) const {
    switch (arm) {
        case RootArm::HdMenu:
            return w_.hd_presence.is_present();
        case RootArm::CoreSettings:
            return !w_.binding.front_end() && w_.mirror.option_table().count != 0;
        case RootArm::CoreOptions:

            return !w_.binding.front_end() && core_options_available();
        case RootArm::System:
            return true;
        case RootArm::kCount:
            return false;
    }
    return false;
}

bool PageFactory::hd_tree() const noexcept {
    if (tree_of(w_.stack.bottom_id()) == OsdTree::Hd)
        return true;
    const auto top = w_.stack.top();
    return w_.hd_presence.is_present() && w_.stack.depth() == 1 && top && top->facts().loading_bar;
}

std::string_view PageFactory::browse_home() const noexcept {
    return w_.binding.browse_home(w_.items.core_name());
}

app::RememberedStem PageFactory::file_stem() const noexcept {
    return w_.binding.file_stem(w_.items.core_name());
}

}
