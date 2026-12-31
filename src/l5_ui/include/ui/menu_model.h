// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/conf_str_cell.h"
#include "app/cheat_catalog_cell.h"
#include "app/config_slot_cell.h"
#include "app/option_cell.h"
#include "app/cheat_store.h"
#include "app/dip_cell.h"
#include "app/launcher_state.h"
#include "app/event.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_presence.h"
#include "app/hd/hd_surface.h"
#include "app/recents/recent_games.h"
#include "app/session_identity.h"
#include "cores/load_notice.h"
#include "proto/status_cell.h"
#include "app/tx_digest_cell.h"
#include "proto/item_table.h"
#include "proto/types.h"
#include "proto/link_op.h"
#include "proto/save_trigger.h"
#include "proto/standard_place.h"
#include "ui/bootcore_countdown.h"
#include "ui/cheats_page.h"
#include "ui/core_cell_mirror.h"
#include "ui/core_resume.h"
#include "ui/core_verbs.h"
#include "ui/cores_entry.h"
#include "ui/hd_focus_memory.h"
#include "ui/hd_key_remap.h"
#include "ui/hotkey_verbs.h"
#include "ui/info_windows.h"
#include "ui/menu_core_binding.h"
#include "ui/menu_diagnostics.h"
#include "ui/menu_knobs.h"
#include "ui/menu_lock.h"
#include "ui/navigator.h"
#include "ui/now_playing.h"
#include "ui/page_arg.h"
#include "ui/page_call.h"
#include "ui/page_factory.h"
#include "ui/saved_baseline.h"
#include "ui/session_facts.h"
#include "ui/osd_style_preference.h"
#include "svc/mount_refusal.h"
#include "ui/page.h"
#include "ui/page_deadlines.h"
#include "ui/page_stack.h"
#include "ui/sdram_latch.h"
#include "ui/show_edge_latch.h"
#include "ui/status_view.h"
#include "ui/transfer_tracker.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"

namespace mister::app {
class IdentityLatch;
struct Event;
}

namespace mister::ui {

class OsdRenderer;
struct BuildEnv;
struct PageContext;

class MenuModel {
    TASTY_SEAT_RESIDENT(Ui);

public:
    bool pump(PageContext& ctx, OsdRenderer& out);

    void on_core_loaded(proto::CoreType type, bool front_end, PageContext& ctx);

    void on_hd_mask(proto::OsdMask m, bool front_end, PageContext& ctx);

    void on_info(app::InfoId id, PageContext& ctx, proto::BindGeneration about = {});

    void post_notice(
        std::string_view text,
        cores::NoticeHold hold,
        proto::BindGeneration gen,
        cores::NoticeOver over = cores::NoticeOver::Core
    );

    void post_result(std::string_view text, proto::BindGeneration gen);

    [[nodiscard]] bool notice_owed() const noexcept { return notice_ && !notice_->raised; }

    void on_mount_refused(svc::MountRefusal reason, PageContext& ctx);
    void on_progress(cores::Progress progress, PageContext& ctx);

    bool drain_notices(PageContext& ctx);
    void on_forecast(app::LoadEstimate estimate, proto::CorrelationTag tag) noexcept;

    void on_setting_written(
        const app::Event::SettingWritten& done,
        proto::CorrelationTag tag,
        PageContext& ctx
    );

    void on_host_edited(
        const app::Event::HostEdited& done,
        proto::CorrelationTag tag,
        PageContext& ctx
    );

    void on_trial_answered(
        const app::Event::TrialAnswered& done,
        proto::CorrelationTag tag,
        PageContext& ctx
    );
    void on_rescue_answered(
        const app::Event::RescueAnswered& done,
        proto::CorrelationTag tag,
        PageContext& ctx
    );

    void on_request_done(proto::CorrelationTag tag, std::int64_t unix_time, PageContext& ctx);

    void on_request_refused(proto::CorrelationTag tag, PageContext& ctx);

    void on_core_load_done(
        proto::CorrelationTag tag,
        std::chrono::sys_seconds at,
        PageContext& ctx
    );

    void on_core_load_failed(proto::CorrelationTag tag, PageContext& ctx);

    const NowPlaying& now_playing() const noexcept { return now_playing_; }

    void close_osd(PageContext& ctx) noexcept;

    void close_for_fatal(PageContext& ctx) noexcept;

    PageStack& stack() noexcept { return stack_; }

    const PageStack& stack() const noexcept { return stack_; }

    Navigator& navigator() noexcept { return nav_; }

    const HdKeyRemap& key_remap() const noexcept { return remap_; }

    HdKeyRemap& key_remap() noexcept { return remap_; }

    HdFocusMemory& hd_focus() noexcept { return hd_focus_; }

    const HdFocusMemory& hd_focus() const noexcept { return hd_focus_; }

    void open_root(PageContext& ctx);

    void open_menu(PageContext& ctx);

    [[nodiscard]] bool menu_up() const noexcept {
        return menu_has_focus() || stack_.key_owner() == PageKeys::Terminal;
    }

    void open_bt_pairing(PageContext& ctx);

    bool open_define_buttons(PageContext& ctx);

    bool offer_user_hold(UserHold hold, PageContext& ctx);

    bool open_gun_calibration(PageContext& ctx);

    bool open_background_sheet(PageContext& ctx);

    bool open_linux_console(PageContext& ctx);

    [[nodiscard]] PageId define_buttons_page(const PageContext& ctx) const noexcept;

    void raise_rescue(PageContext& ctx);

    [[nodiscard]] bool rescue_open() const noexcept { return stack_.bottom_id() == PageId::Rescue; }

    const app::recents::RecentGames& recent_games() const noexcept { return recent_games_; }

    bool bt_pairing_active() const noexcept { return stack_.any_bt_pairing(); }

    void set_item_table(proto::ItemTable t, PageContext& ctx);

    const proto::ItemTable& item_table() const noexcept { return items_; }

    struct Wiring {
        CoreCellMirror::Wiring cells;
        const app::LauncherStateCell& launcher;
    };

    explicit MenuModel(Wiring w) noexcept
        : mirror_(w.cells),
          launcher_cell_(w.launcher),
          cheats_(w.cells.cheats),
          identity_(w.cells.identity),
          diagnostics_(
              MenuDiagnostics::Wiring{stack_, deadlines_, mirror_, show_latch_, sdram_latch_}
          ) {}

    void forget_cells(SessionFacts& session) noexcept {
        mirror_.forget();
        binding_.depart();
        session.departed = true;
    }

    const app::DipTable& dip_table() const noexcept { return mirror_.dip_table(); }

    const app::OptionTable& option_table() const noexcept { return mirror_.option_table(); }

    const app::ConfigSlotTable& config_slot_table() const noexcept {
        return mirror_.config_slot_table();
    }

    [[nodiscard]] bool cells_pending() const noexcept;

    [[nodiscard]] bool connect_pending(const PageContext& ctx) const noexcept;

    [[nodiscard]] bool settings_pending(
        const PageContext& ctx,
        os::RawMonotonicClock::time_point now
    ) const noexcept;

    [[nodiscard]] bool status_pending(const PageContext& ctx) const noexcept;

    [[nodiscard]] bool volume_pending(const PageContext& ctx) const noexcept;

    void repeat_hotkey(proto::KeyCode code, PageContext& ctx);

    const StatusView& status_words() const noexcept { return mirror_.status_words(); }

    void set_flat(bool on) noexcept { flat_ = on; }

    bool flat() const noexcept { return flat_; }

    [[nodiscard]] bool open_indicators(PageContext& ctx);
    bool close_indicators(PageContext& ctx);

    bool menu_present() const noexcept;

    bool allow_cfg_switch() const;

    bool osd_open() const noexcept { return !stack_.empty(); }

    bool menu_has_focus() const noexcept { return stack_.any_takes_focus(); }

    proto::BindGeneration conf_gen() const noexcept { return mirror_.conf_gen(); }

    [[nodiscard]] app::hd::HdOsdStatus::Badge pause_badge() const noexcept;

    proto::LinkOp::OsdShow osd_show() const noexcept {
        if (!osd_open())
            return proto::LinkOp::OsdShow::Off;
        return menu_has_focus() ? proto::LinkOp::OsdShow::Menu : proto::LinkOp::OsdShow::Overlay;
    }

    bool global_hotkeys_allowed() const noexcept;

    [[nodiscard]] bool keys_captured() const noexcept;

    [[nodiscard]] bool classic_presses() const noexcept;

    void set_core_type(proto::CoreType t) noexcept { binding_.set_core_type(t); }

    proto::CoreType core_type() const noexcept { return binding_.core_type(); }

    bool ui_capable() const noexcept { return binding_.ui_capable(); }

    void set_front_end(bool on) noexcept { binding_.set_front_end(on); }

    bool front_end() const noexcept { return binding_.front_end(); }

    [[nodiscard]] bool front_end_live() const noexcept {
        return binding_.front_end() && !binding_.departed();
    }

    app::hd::HdUnder hd_under() const noexcept {
        return binding_.front_end() ? app::hd::HdUnder::FrontEnd : app::hd::HdUnder::Core;
    }

    [[nodiscard]] bool launcher_hosting() const noexcept {
        return launcher_cell_.sample().value.hosting;
    }

    void follow_hd_presence(app::hd::HdPresence presence, PageContext& ctx);

    [[nodiscard]] app::hd::HdPresence hd_presence() const noexcept { return hd_presence_; }

    [[nodiscard]] std::optional<os::RawMonotonicClock::time_point>
    hd_open_owed_since() const noexcept {
        return hd_open_owed_;
    }

    void set_osd_style(bool hd) noexcept { style_.boot_hd(hd); }

    void set_hd_look(app::HdLook look) noexcept { style_.boot_look(look); }

    void set_menu_knobs(MenuKnobs k) noexcept;

    MenuLock& lock() noexcept { return lock_; }

    const BootcoreCountdown& bootcore() const noexcept { return bootcore_; }

    OsdStylePreference& style() noexcept { return style_; }

    const OsdStylePreference& style() const noexcept { return style_; }

    bool hd_tree() const noexcept;

    static constexpr std::size_t kHdWindowDepths = 16;

    bool describe_top(app::hd::PageDescription& out, PageContext& ctx);

    void request_repaint() noexcept { repaint_ = true; }

    bool repaint_pending() const noexcept { return repaint_; }

    [[nodiscard]] bool take_menu_key_read() noexcept {
        return std::exchange(menu_key_read_, false);
    }

    bool status_due(os::RawMonotonicClock::time_point now) const noexcept {
        return binding_.front_end() && binding_.ui_capable() && deadlines_.status_due(now);
    }

    bool deadline_due(os::RawMonotonicClock::time_point now) const noexcept {
        return status_due(now) || deadlines_.fired(now);
    }

    void invalidate_surface() noexcept {
        invalidate_ = true;
        repaint_ = true;
    }

    proto::OsdMask hd_mask() const noexcept { return hd_mask_; }

    proto::OsdMask sdram_cfg() const noexcept {
        return sdram_latch_.cfg().value_or(proto::OsdMask{});
    }

    [[nodiscard]] bool core_options_unsaved() const noexcept {
        return baseline_.unsaved(mirror_.status_words());
    }

    const MenuDiagnostics& diagnostics() const noexcept { return diagnostics_; }

private:
    friend struct MenuModelTestAccess;

    [[nodiscard]] MenuParts parts_() noexcept;

    [[nodiscard]] PageCall lend_(PageContext& ctx) noexcept { return PageCall{ctx, parts_()}; }

    [[nodiscard]] PageFactory::Parts build_parts_() const noexcept;
    void rebuild_masked_(Page& page, const PageFactory::Parts& parts, PageCall& at);

    [[nodiscard]] BuildEnv build_env_(proto::SubmenuNo page, PageContext& ctx) noexcept;

    void apply(const Transition& t, PageContext& ctx);

    void note_core_page_();

    void reopen_core_page_(PageContext& ctx);

    void leave_empty_core_page_(PageContext& ctx);
    [[nodiscard]] bool empty_core_page_on_top_(PageContext& ctx);

    void refuse_core_sub_page_(const Transition::Push& refused, PageContext& ctx);

    void enter_top_(PageContext& ctx);
    void select_top_(RowIndex row, PageContext& ctx);
    void retire_(std::unique_ptr<Page> page, PageContext& ctx) noexcept;

    void close_pages_(PageContext& ctx) noexcept;

    void swap_top_(std::unique_ptr<Page> next, PageContext& ctx);

    void pop_top_(PageContext& ctx);

    [[nodiscard]] bool hd_open_waits_() const noexcept;

    void open_owed_root_(PageContext& ctx);

    void return_console_(PageContext& ctx);
    [[nodiscard]] bool leave_console_(const UiEvent& ev, PageContext& ctx);

    void replace_root_(PageContext& ctx);

    struct RootShape {
        infra::Tally pages{};
        PageId top = PageId::None;
        friend constexpr bool operator==(RootShape, RootShape) = default;
    };

    [[nodiscard]] RootShape root_shape_() const noexcept;

    void drop_owed_hd_() noexcept;

    [[nodiscard]] bool hd_open_ends_(app::hd::HdPresence presence) const noexcept;

    void open_choice_list_(PageContext& ctx);

    void forget_hd_window_(StackDepth level) noexcept;

    void sync_cells(PageContext& ctx);

    void stamp_session(PageContext& ctx) const noexcept;
    void seed_navigator(PageContext& ctx) noexcept;

    void follow_mask_(MenuMask mask, RowIndex selection) noexcept;

    [[nodiscard]] PageId core_root_(PageContext& ctx);

    void drop_pages_(PageContext& ctx) noexcept;

    void disarm_launches_(PageContext& ctx) noexcept;

    void latch_browse_home() noexcept;
    [[nodiscard]] std::string_view browse_home() const noexcept;
    [[nodiscard]] app::RememberedStem file_stem() const noexcept;

    void arm_auto_pop(const PageContext& ctx) noexcept;

    bool push_info(PageContext& ctx, app::InfoId id);

    void raise_overlay(std::unique_ptr<Page> p, PageContext& ctx);
    void place_overlay(std::unique_ptr<Page> p, PageContext& ctx);

    struct KeyPhase {
        bool did = false;
        bool round_over = false;
    };

    KeyPhase pump_key_(PageContext& ctx);

    bool tick_top_(PageContext& ctx);

    [[nodiscard]] Transition route_answer_(Transition own, PageContext& ctx);

    bool open_find_(PageContext& ctx, const UiEvent& ev);

    [[nodiscard]] bool settings_on_top_();

    void open_chord_root_(PageContext& ctx, const UiEvent& ev);

    void open_unlock_(PageContext& ctx);

    void raise_bootcore_(PageContext& ctx);

    void raise_info_windows_(PageContext& ctx);

    void raise_volume_window_(PageContext& ctx);

    void raise_core_notice_(PageContext& ctx);

    void rearm_notice_(const PageContext& ctx) noexcept;

    [[nodiscard]] bool keep_for_core_(
        app::InfoId id,
        proto::BindGeneration about,
        const PageContext& ctx
    );

    static constexpr std::chrono::seconds kErrorNoticeShown{8};

    struct HeldNotice {
        std::string text{};
        cores::NoticeHold hold = cores::NoticeHold::Info;
        proto::BindGeneration gen{};
        bool raised = false;
        os::RawMonotonicClock::time_point until{};
        app::InfoId id = app::InfoId::None;
        bool early = false;
        cores::NoticeOver over = cores::NoticeOver::Core;
        bool result = false;
    };

    void raise_usb_wait_(PageContext& ctx);

    bool show_progress(PageContext& ctx, cores::Progress progress);

    std::unique_ptr<Page> make_page(PageId id, const PageArg& arg, PageContext& ctx);

    void refresh_recent_(PageContext& ctx);

    [[nodiscard]] std::span<const app::recents::PlayedHistory::Record> played_records_(
        PageContext& ctx
    );

    [[nodiscard]] app::recents::RecentGames::Played played_record_(
        const app::RememberedStem& stem
    ) const noexcept;

    PageStack stack_;
    NowPlaying now_playing_{};

    app::recents::RecentGames recent_games_{};

    infra::IndexedArray<RowIndex, kHdWindowDepths, StackDepth> hd_window_first_{};
    Navigator nav_;
    HdKeyRemap remap_;
    HdFocusMemory hd_focus_;
    CheatCursor cheat_cursor_{};

    CoreVerbs verbs_{};
    OsdStylePreference style_{true};

    CoreResume resume_{};

    MenuCoreBinding binding_{};
    app::hd::HdPresence hd_presence_{};

    std::optional<os::RawMonotonicClock::time_point> hd_open_owed_{};

    std::optional<RootShape> hd_awaits_sink_{};
    PageId hd_classic_ = PageId::System;
    bool repaint_ = false;
    bool menu_key_read_ = false;

    proto::BindGeneration settings_gen_{};

    bool status_moved_ = false;
    BootcoreCountdown bootcore_{};
    bool bootcore_window_owed_ = false;
    MenuLock lock_{};
    bool lock_seeded_ = false;
    InfoWindows info_windows_{};
    std::optional<HeldNotice> notice_{};
    bool usb_wait_spent_ = false;
    HotkeyVerbs hotkeys_{};
    CoresEntry cores_{};
    proto::OsdMask hd_mask_{};

    SdramLatch sdram_latch_{};
    proto::ItemTable items_{};
    std::optional<proto::StandardPlace> pause_row_{};

    CoreCellMirror mirror_;

    SavedBaseline baseline_;
    const app::LauncherStateCell& launcher_cell_;
    app::CheatStore& cheats_;
    const app::IdentityLatch& identity_;
    bool flat_ = false;

    PageDeadlines deadlines_{};
    bool invalidate_ = false;

    ShowEdgeLatch show_latch_{};

    TransferTracker transfers_{};

    MenuDiagnostics diagnostics_;

    PageFactory factory_{};
};

}
