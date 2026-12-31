// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/page_factory.h"

#include <iterator>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

#include "app/docs_folders.h"
#include "app/fb_terminal_host.h"
#include "app/hd/hd_presence.h"
#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "cores/cheat_lookup.h"
#include "cores/core_folders.h"
#include "infra/message_sum.h"
#include "proto/item_table.h"

#include "ui/about_page.h"
#include "ui/bluetooth_plan.h"
#include "ui/browser_launch.h"
#include "ui/browser_page.h"
#include "ui/choice_list_page.h"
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
#include "ui/hd_options_spec.h"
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
#include "ui/ini_list_page.h"
#include "ui/misc_page.h"
#include "ui/mt32_usb_page.h"
#include "ui/network_plan.h"
#include "ui/now_playing.h"
#include "ui/options_model.h"
#include "ui/osd_style_preference.h"
#include "ui/page_call.h"
#include "ui/page_context.h"
#include "ui/saved_baseline.h"
#include "ui/document_launch.h"
#include "ui/reader_launch.h"
#include "ui/script_launch.h"
#include "ui/script_run_page.h"
#include "ui/select_ini_page.h"
#include "ui/status_view.h"
#include "ui/storage_check_page.h"
#include "ui/system_page.h"
#include "ui/system_facts.h"
#include "ui/text_entry_page.h"
#include "ui/text_entry_request.h"
#include "ui/uart_baud_page.h"
#include "ui/uart_mode_page.h"
#include "ui/uart_page.h"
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

}

std::optional<std::string> PageFactory::running_manual_(
    const PageView& at,
    const Parts& parts
) const {
    const NowPlaying& now = at.menu.now_playing;
    const CoreCellMirror& mirror = parts.mirror;
    if (!at.ctx.storage || !now.game_loaded())
        return std::nullopt;
    const std::optional<app::SessionIdentity> cid = parts.identity.copy();
    if (!cid)
        return std::nullopt;
    const cores::CoreFolders folders = app::folders_of(*cid);
    const cores::CheatLookup look = cid->policy().cheats;
    const NowPlaying::Played& game = now.last();
    const std::string_view path = game.path.view();
    std::string cd_core{};
    if (look.cd_asset_layout && game.row && game.row->kind == proto::FileRowKind::Mount) {
        cd_core = folders.save.view();
        cd_core += look.cd_dir_suffix;
    }
    const std::string serial = look.by_disc_serial ? mirror.disc_serial(path) : std::string{};
    return app::game_manual_of(
        *at.ctx.storage,
        at.ctx.files,
        {.core = folders.save.view(),
         .path = path,
         .crc = mirror.content_crc(path),
         .serial = serial,
         .cd_core = cd_core}
    );
}

std::unique_ptr<Page> PageFactory::make_page(
    PageId id,
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::size_t slot = infra::ordinal(id);

    if (slot >= kPageHome.size() || kPageHome[slot].builder != PageBuilder::MakePage)
        return nullptr;
    if (!arg.fits(page_takes(id)))
        return nullptr;

    return (this->*kBuilders[slot].build)(arg, at, parts);
}

std::unique_ptr<Page> PageFactory::build_select_ini_(
    const PageArg&,
    PageCall&,
    const Parts&
) const {
    return std::make_unique<SelectIniPage>();
}

std::unique_ptr<Page> PageFactory::build_mt32_usb_(const PageArg&, PageCall&, const Parts&) const {
    return std::make_unique<Mt32UsbPage>();
}

std::unique_ptr<Page> PageFactory::build_storage_check_(
    const PageArg&,
    PageCall& at,
    const Parts&
) const {
    return make_storage_check_page(app::checker_of(at.ctx.sys.tools));
}

std::unique_ptr<Page> PageFactory::build_ini_list_(const PageArg&, PageCall&, const Parts&) const {
    return std::make_unique<IniListPage>();
}

std::unique_ptr<Page> PageFactory::build_misc_(const PageArg&, PageCall&, const Parts&) const {
    return std::make_unique<MiscPage>();
}

std::unique_ptr<Page> PageFactory::build_about_(const PageArg&, PageCall& at, const Parts&) const {
    return std::make_unique<AboutPage>(at.ctx.sys, at.menu.items);
}

std::unique_ptr<Page> PageFactory::build_video_proc_(
    const PageArg&,
    PageCall&,
    const Parts& parts
) const {
    return std::make_unique<VideoProcPage>(parts.tree);
}

std::unique_ptr<Page> PageFactory::build_system_(
    const PageArg&,
    PageCall& at,
    const Parts& parts
) const {

    SessionFacts session = at.ctx.session;
    session.tree = parts.tree;
    return make_system_page(at.ctx.sys, session);
}

std::unique_ptr<Page> PageFactory::build_browser_(
    const PageArg&,
    PageCall& at,
    const Parts& parts
) const {

    if (!at.ctx.launches.browser || !at.ctx.storage)
        return nullptr;
    std::optional<BrowserSession::Request> req = at.ctx.launches.browser->take();
    if (!req)
        return nullptr;
    return std::make_unique<BrowserPage>(
        static_cast<BrowserSession::Request&&>(*req),
        parts.opener_rows
    );
}

std::unique_ptr<Page> PageFactory::build_script_run_(
    const PageArg&,
    PageCall& at,
    const Parts&
) const {
    if (!at.ctx.launches.script)
        return nullptr;
    std::optional<ScriptLaunch::Request> armed = at.ctx.launches.script->take();
    if (!armed)
        return nullptr;
    return std::make_unique<ScriptRunPage>(static_cast<ScriptLaunch::Request&&>(*armed));
}

std::unique_ptr<Page> PageFactory::build_fb_terminal_(
    const PageArg&,
    PageCall& at,
    const Parts&
) const {

    if (at.ctx.launches.document)
        if (const std::optional<DocumentLaunch::Request> document = at.ctx.launches.document
                                                                        ->take())
            return std::make_unique<FbTerminalPage>(*document, at.ctx.terminal);

    std::optional<ScriptLaunch::Request> armed{};
    if (at.ctx.launches.script)
        armed = at.ctx.launches.script->take();
    if (armed)
        return std::make_unique<FbTerminalPage>(
            static_cast<ScriptLaunch::Request&&>(*armed),
            at.ctx.terminal
        );

    if (!at.ctx.terminal)
        return nullptr;
    return std::make_unique<FbTerminalPage>(at.ctx.terminal);
}

std::unique_ptr<Page> PageFactory::build_cheats_(
    const PageArg&,
    PageCall&,
    const Parts& parts
) const {

    if (parts.cheats.count() == 0)
        return nullptr;
    return std::make_unique<CheatsPage>();
}

std::unique_ptr<Page> PageFactory::build_core_options_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_core_options_page_(*arg.submenu_or_root(), at, parts);
}

std::unique_ptr<Page> PageFactory::build_core_settings_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_core_settings_page_(*arg.submenu_or_root(), at, parts);
}

std::unique_ptr<Page> PageFactory::build_config_slots_(
    const PageArg& arg,
    PageCall&,
    const Parts& parts
) const {
    if (parts.mirror.config_slot_table().count == cores::ConfigSlotCount{})
        return nullptr;
    return std::make_unique<ConfigSlotsPage>(*arg.slots_mode(), parts.mirror.conf_gen());
}

std::unique_ptr<Page> PageFactory::build_arcade_dip_(
    const PageArg&,
    PageCall&,
    const Parts& parts
) const {

    if (parts.mirror.dip_table().labels.count.empty())
        return nullptr;
    return std::make_unique<DipsPage>();
}

std::unique_ptr<Page> PageFactory::build_joy_map_(
    const PageArg&,
    PageCall& at,
    const Parts& parts
) const {

    if (!at.ctx.joymap || !at.ctx.writes)
        return nullptr;
    JoyMapPage::Spec spec{};
    spec.front_end = parts.binding.front_end();
    if (const std::optional<app::SessionIdentity> cid = at.ctx.identity.copy()) {
        spec.front_end = cid->policy().front_end;
        spec.core = std::string(cid->core.view());
        spec.j_names = std::string(cid->j_names.view());
    }
    return std::make_unique<JoyMapPage>(static_cast<JoyMapPage::Spec&&>(spec), at);
}

std::unique_ptr<Page> PageFactory::build_confirm_(
    const PageArg&,
    PageCall& at,
    const Parts&
) const {
    if (!at.ctx.launches.confirm)
        return nullptr;
    std::optional<ConfirmPage::Spec> spec = at.ctx.launches.confirm->take();
    if (!spec)
        return nullptr;
    return std::make_unique<ConfirmPage>(std::move(*spec));
}

std::unique_ptr<Page> PageFactory::build_text_entry_(
    const PageArg&,
    PageCall& at,
    const Parts&
) const {
    std::optional<TextEntryRequest> request;
    if (at.ctx.launches.entry)
        request = at.ctx.launches.entry->take();
    if (!request)
        return nullptr;
    return std::make_unique<TextEntryPage>(*request);
}

std::unique_ptr<Page> PageFactory::build_hd_menu_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {

    if (parts.binding.front_end())
        return make_hd_list_(std::make_unique<HdHomePlan>(plan_inputs_(arg, at, parts)), arg, at);
    return make_hd_list_(std::make_unique<HdRootPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_core_settings_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const proto::SubmenuNo page = *arg.submenu_or_root();
    std::string title{"Core settings"};
    if (page != proto::kRootSubmenu) {
        const std::optional<std::string_view> declared = declared_title(at.menu.items, page);
        title = declared ? hd_label(*declared) : std::string{};
    }
    BuildEnv env = build_env(page, at.view(), parts);

    const std::optional<std::string> manual = running_manual_(at.view(), parts);
    if (manual && env.manual.assign(*manual))
        env.manual_available = true;

    at.menu.baseline.take(at.menu.items, parts.mirror.status_words());
    const HdOptionsSpec hd{
        .slots = env.slots,
        .facts = place_facts_(at.view(), parts),
        .offers_overrides = !parts.binding.front_end(),
        .manual = env.manual,
    };
    auto p = std::make_unique<CoreOptionsPage>(at.menu.items, env, title, hd, at);
    if (p->model().empty_page() || p->empty(at.view()))
        return nullptr;
    return p;
}

std::unique_ptr<Page> PageFactory::build_hd_core_about_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdCoreAboutPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_settings_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdSettingsPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_controllers_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(
        std::make_unique<HdControllersPlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_hd_display_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdDisplayPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_about_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdAboutPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_media_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdMediaPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_slot_sheet_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdSlotSheetPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_recent_games_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(
        std::make_unique<HdRecentGamesPlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_network_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<NetworkPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_wifi_networks_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<WifiNetworksPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_wifi_saved_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<WifiSavedPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_wifi_advanced_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<WifiAdvancedPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_country_pick_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<CountryPickPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_bluetooth_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<BluetoothPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_bt_pair_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<BtPairPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_bt_devices_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<BtDevicesPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::make_core_options_page_(
    proto::SubmenuNo page,
    PageCall& at,
    const Parts& parts
) const {
    std::string_view title = parts.binding.shown_name(at.menu.items.core_name());
    if (page != proto::kRootSubmenu)
        title = declared_title(at.menu.items, page).value_or(title);
    BuildEnv env = build_env(page, at.view(), parts);

    std::optional<std::string> manual = running_manual_(at.view(), parts);
    env.manual_available = manual.has_value();
    auto p = std::make_unique<CoreOptionsPage>(at.menu.items, env, title, at);
    if (manual)
        p->offer_manual(std::move(*manual));

    if (p->model().empty_page())
        return nullptr;
    return p;
}

std::unique_ptr<Page> PageFactory::make_core_settings_page_(
    proto::SubmenuNo page,
    PageCall& at,
    const Parts& parts
) const {
    if (parts.mirror.option_table().count == 0 || !parts.mirror.option_table().holds_page(page))
        return nullptr;
    CoreSettingsPage::Spec spec{};
    spec.page = page;

    const std::optional<std::string_view> declared = parts.mirror.option_table().title(page);
    spec.title = declared
        ? std::string(*declared)
        : (page == proto::kRootSubmenu ? std::string(at.menu.items.core_name()) : std::string{});

    const BuildEnv env = build_env(page, at.view(), parts);
    spec.osd_mask = env.hdmask;
    spec.custom_aspect_ratio[0] = env.custom_aspect_ratio[0];
    spec.custom_aspect_ratio[1] = env.custom_aspect_ratio[1];
    spec.conf_gen = env.conf_gen;
    spec.file_stem = env.file_stem;
    spec.host = env.host;
    auto p = std::make_unique<CoreSettingsPage>(static_cast<CoreSettingsPage::Spec&&>(spec), at);
    if (p->empty(at.view()))
        return nullptr;
    return p;
}

std::unique_ptr<Page> PageFactory::build_settings_group_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::optional<SettingQuery> query = arg.settings_query();
    if (!query)
        return nullptr;
    return make_hd_list_(
        std::make_unique<SettingsPlan>(plan_inputs_(arg, at, parts), *query),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_value_sheet_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::optional<svc::SettingId> id = arg.setting();
    if (!id)
        return nullptr;
    return make_hd_list_(
        std::make_unique<ValueSheetPlan>(plan_inputs_(arg, at, parts), *id),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_structured_value_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::optional<svc::SettingId> id = arg.setting();
    if (!id)
        return nullptr;
    return make_hd_list_(
        std::make_unique<StructuredValuePlan>(plan_inputs_(arg, at, parts), *id),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_background_sheet_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(
        std::make_unique<FrontEndBgSheetPlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_status_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdStatusPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_status_pane_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::optional<StatusPane> pane = arg.pane();
    if (!pane)
        return nullptr;
    std::unique_ptr<IHdPlan> plan = make_status_pane(plan_inputs_(arg, at, parts), *pane);
    if (!plan)
        return nullptr;
    return make_hd_list_(std::move(plan), arg, at);
}

std::unique_ptr<Page> PageFactory::build_date_time_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdDateTimePlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_time_zone_pick_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdTimeZonePlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_services_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdServicesPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_trial_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::optional<svc::SettingId> id = arg.setting();
    if (!id)
        return nullptr;
    return make_hd_list_(std::make_unique<HdTrialPlan>(plan_inputs_(arg, at, parts), *id), arg, at);
}

std::unique_ptr<Page> PageFactory::build_settings_profile_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(
        std::make_unique<HdSettingsProfilePlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_serial_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (parts.tree != OsdTree::Hd)
        return std::make_unique<UartPage>();
    return make_hd_list_(std::make_unique<HdSerialPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_uart_mode_(const PageArg&, PageCall&, const Parts&) const {
    return std::make_unique<UartModePage>();
}

std::unique_ptr<Page> PageFactory::build_uart_baud_(const PageArg&, PageCall&, const Parts&) const {
    return std::make_unique<UartBaudPage>();
}

std::unique_ptr<Page> PageFactory::build_choice_list_(
    const PageArg&,
    PageCall& at,
    const Parts&
) const {
    auto page = std::make_unique<ChoiceListPage>(at);
    if (page->empty())
        return nullptr;
    return page;
}

std::unique_ptr<Page> PageFactory::build_mt32pi_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdMt32PiPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_cheats_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdCheatsPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_dips_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdDipsPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_video_proc_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdVideoProcPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_table_settings_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(
        std::make_unique<HdTableOptionsPlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_hd_choice_list_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdChoiceListPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_controller_devices_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdDevicesPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_controller_device_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdDevicePlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_controller_players_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    return make_hd_list_(std::make_unique<HdPlayersPlan>(plan_inputs_(arg, at, parts)), arg, at);
}

std::unique_ptr<Page> PageFactory::build_hd_input_tester_(
    const PageArg& arg,
    PageCall& at,
    const Parts&
) const {
    HdInputTesterPage::Spec spec{.device = arg.device().value_or(svc::KeyHash{})};
    const app::input::DeviceRoster* roster = controller_roster(at.ctx);
    const infra::OptRef<const app::input::RosterEntry> entry = roster
        ? roster->find(spec.device)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (entry && at.ctx.settings) {
        const std::optional<svc::SettingNumber> radius = device_deadzone(*at.ctx.settings, *entry);
        const std::optional<std::uint8_t> byte = radius ? radius->byte() : std::nullopt;
        if (const std::optional<svc::Deadzone> dz = byte ? svc::Deadzone::of(*byte) : std::nullopt)
            spec.deadzone = *dz;
    }
    return std::make_unique<HdInputTesterPage>(spec);
}

std::unique_ptr<Page> PageFactory::build_hd_define_wizard_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.controllers)
        return nullptr;
    HdDefineWizardPage::Spec spec{};
    bool front_end = parts.binding.front_end();
    if (const std::optional<app::SessionIdentity> cid = at.ctx.identity.copy()) {
        front_end = cid->policy().front_end;
        spec.core = std::string(cid->core.view());
        spec.j_names = std::string(cid->j_names.view());
    }
    spec.first = front_end ? DefineSession::Pass::System : DefineSession::Pass::Core;
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (device.is_bound())
        spec.only = device;
    return std::make_unique<HdDefineWizardPage>(std::move(spec));
}

std::unique_ptr<Page> PageFactory::build_hd_reader_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.launches.reader)
        return nullptr;
    std::optional<ReaderLaunch::Request> armed = at.ctx.launches.reader->take();
    if (!armed)
        return nullptr;
    return make_hd_list_(
        std::make_unique<HdReaderPlan>(plan_inputs_(arg, at, parts), std::move(*armed)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_hd_script_pane_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.launches.script)
        return nullptr;
    std::optional<ScriptLaunch::Request> armed = at.ctx.launches.script->take();
    if (!armed)
        return nullptr;
    return make_hd_list_(
        std::make_unique<HdScriptPanePlan>(plan_inputs_(arg, at, parts), std::move(*armed)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_hd_config_slots_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::optional<ConfigSlotsMode> mode = arg.slots_mode();
    if (!mode)
        return nullptr;
    return make_hd_list_(
        std::make_unique<HdConfigSlotsPlan>(plan_inputs_(arg, at, parts), *mode),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_hd_state_slots_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    const std::optional<ConfigSlotsMode> mode = arg.slots_mode();
    if (!mode)
        return nullptr;
    return make_hd_list_(
        std::make_unique<HdStateSlotsPlan>(plan_inputs_(arg, at, parts), *mode),
        arg,
        at
    );
}

HdPlanInputs PageFactory::plan_inputs_(const PageArg& arg, PageCall& at, const Parts& parts) const {
    return HdPlanInputs{
        .at = at,
        .env = build_env(proto::kRootSubmenu, at.view(), parts),
        .arg = arg,
        .classic = parts.hd_classic,
        .front_end = parts.binding.front_end(),
        .mirror = infra::OptRef<const CoreCellMirror>{parts.mirror},
        .facts = place_facts_(at.view(), parts),
    };
}

PlaceFacts PageFactory::place_facts_(const PageView& at, const Parts& parts) const noexcept {
    return PlaceFacts{
        .savestate_declared = parts.mirror.savestate_declared(),
        .savestate_live = at.ctx.core.savestate_live()
    };
}

std::unique_ptr<Page> PageFactory::make_hd_list_(
    std::unique_ptr<IHdPlan> plan,
    const PageArg& arg,
    PageCall& at
) const {
    auto p = std::make_unique<HdListPage>(std::move(plan), arg, at.view());

    if (p->empty(at.view())) {
        p->on_exit(at);
        return nullptr;
    }
    return p;
}

BuildEnv PageFactory::build_env(
    proto::SubmenuNo page,
    const PageView& at,
    const Parts& parts
) const noexcept {
    BuildEnv env;

    env.hdmask = parts.hd_mask;
    env.page = page;
    env.flat = parts.flat;

    env.core_dir = parts.binding.front_end() ? std::string_view{}
                                             : parts.binding.browse_home(at.menu.items.core_name());
    env.file_stem = parts.binding.front_end() ? app::RememberedStem{}
                                              : parts.binding.file_stem(at.menu.items.core_name());

    {
        const std::optional<app::SessionIdentity> cid = parts.identity.copy();
        if (cid) {
            if (!cid->policy().cue_browse_dir.empty())
                env.cue_dir = cid->policy().cue_browse_dir;

            constexpr std::size_t kSlotsInAByte = std::numeric_limits<std::uint8_t>::max();
            env.slots = cid->slots.first(std::min(cid->slots.size(), kSlotsInAByte));
            env.image_no_zip = cid->policy().image_rows_no_zip;
            env.host = infra::OptRef<const cores::HostPolicy>{cid->policy()};
        }
    }

    env.cheats_available = parts.cheats.count() != 0;
    env.manual_available = false;
    env.dip_count = parts.mirror.dip_table().labels.count;
    env.conf_gen = parts.mirror.conf_gen();

    if (at.ctx.settings) {
        const auto pairs = at.ctx.settings->config().custom_aspect_ratios();
        for (std::size_t i = 0; i < std::size(env.custom_aspect_ratio); ++i)
            env.custom_aspect_ratio[i] = pairs[i];
    }
    return env;
}

bool PageFactory::core_options_available(const PageView& at, const Parts& parts) const {
    OptionsModel probe;
    probe.build(at.menu.items, build_env(proto::kRootSubmenu, at, parts));
    return !probe.selectable_count().empty() && !probe.empty_page();
}

bool PageFactory::root_arm_holds(RootArm arm, const PageView& at, const Parts& parts) const {
    switch (arm) {
        case RootArm::HdMenu:
            return parts.hd_presence.is_present();
        case RootArm::CoreSettings:
            return !parts.binding.front_end() && parts.mirror.option_table().count != 0;
        case RootArm::CoreOptions:

            return !parts.binding.front_end() && core_options_available(at, parts);
        case RootArm::System:
            return true;
        case RootArm::kCount:
            return false;
    }
    return false;
}

}
