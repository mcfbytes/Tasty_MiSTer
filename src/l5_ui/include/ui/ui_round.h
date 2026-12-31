// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "app/autosave_cells.h"
#include "app/autosave_knobs.h"
#include "app/conf_str_cell.h"
#include "app/hd/hd_presence.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/hd/hd_status_slots.h"
#include "app/hd/page_description.h"
#include "app/idle_knobs.h"
#include "app/ini_cell.h"
#include "app/info_decoder.h"
#include "app/info_notice.h"
#include "app/core_input_binding.h"
#include "app/input/joymap_ends.h"
#include "app/input/key_focus.h"
#include "app/link_tx_channel.h"
#include "app/osd_wire.h"
#include "app/input/raw_key_edge.h"
#include "app/save_director_status.h"
#include "app/ui_page_record.h"
#include "app/ui_pass_work.h"
#include "app/ui_round_port.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "os/kernel_rt.h"
#include "infra/prelude.h"
#include "proto/link_event.h"
#include "proto/reset_edge.h"
#include "ui/autosave_clock.h"
#include "ui/browser_launch.h"
#include "ui/confirm_launch.h"
#include "ui/first_boot_notice.h"
#include "ui/slot_starts.h"
#include "ui/settings/find_entry.h"
#include "ui/connect_views.h"
#include "ui/text_entry_launch.h"
#include "ui/front_end_background.h"
#include "ui/front_end_console_flag.h"
#include "ui/front_end_idle_clock.h"
#include "ui/indicator_board.h"
#include "ui/key_decoder.h"
#include "ui/load_watch.h"
#include "ui/menu_key_hold.h"
#include "ui/menu_model.h"
#include "ui/navigator.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/panel_buttons.h"
#include "ui/document_launch.h"
#include "ui/reader_launch.h"
#include "ui/script_launch.h"
#include "ui/ui_pass.h"
#include "app/core_notice.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/wake_flag.h"
#include "svc/nic_status.h"

namespace mister::app {
class IOutputGeometry;
class VideoPump;
class HpsFramebuffer;
}

namespace mister::app::hd {
class HdOsdScreen;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

class IHostSampler;
class IOsdVisibleFile;

class UiRound : public app::IUiRoundPort {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        const IBrowseSource& browse;
        app::LinkTxChannel<SeatTag::Ui>& link_tx;
        IHostSampler& sampler;
        IOsdVisibleFile& osd_file;
        const app::ConfStrCell& conf_str;

        const app::IdleKnobsCell& idle;

        const app::IniCell& ini;

        app::UiPageCell& page_cell;

        infra::OptRef<app::hd::HdOsdScreen> hd{};

        infra::OptRef<app::recents::UiWriteLane> writes{};

        infra::OptRef<const app::VideoPump> video{};
        infra::OptRef<const app::HpsFramebuffer> fb{};

        infra::OptRef<const app::IOutputGeometry> output{};

        infra::OptRef<const app::AutosaveKnobsCell> autosave{};
        infra::OptRef<const app::SaveDirectorCell> save_director{};

        infra::OptRef<app::MenuFocusCell> menu_focus{};

        infra::OptRef<const app::InfoNoticeCell> info_notices{};

        infra::OptRef<const app::CoreNoticeCell> core_notice{};
        infra::OptRef<const app::DiskNoticeCell> disk_notices{};
        infra::OptRef<const app::CartNoticeCell> cart_notices{};
        infra::OptRef<const app::TapeCell> tape{};

        infra::OptRef<const svc::NicStatusCell> nic{};

        infra::OptRef<app::hd::HdFatalCell> fatal{};
        infra::OptRef<xthread::WakeFlag> main_stop{};
    };

    struct InputEnds {
        app::input::KeyFocusCell& key_focus;
        const app::CoreInputBinding& binding;
        infra::OptRef<const app::input::JoyMapEnds> joymap{};
    };

    UiRound(
        app::OsdWire& osd,
        InputEnds ends,
        const os::IClock& clock,
        MenuModel& model,
        PageContext& ctx,
        Wiring w
    ) noexcept
        : model_(model),
          renderer_(osd.surface()),
          decoder_(clock),
          ctx_(ctx),
          key_focus_(ends.key_focus),
          binding_(ends.binding),
          hd_(w.hd),
          video_(w.video),
          fb_(w.fb),
          output_(w.output),
          ui_tx_(w.link_tx),
          clock_(clock),
          sampler_(w.sampler),
          osd_file_(w.osd_file),
          info_(w.conf_str),
          info_notices_(w.info_notices),
          core_notice_(w.core_notice),
          disk_notices_(w.disk_notices),
          cart_notices_(w.cart_notices),
          tape_(w.tape),
          nic_(w.nic),
          writes_(w.writes),
          idle_(w.idle),
          ini_(w.ini),
          page_cell_(w.page_cell),
          front_end_(w.idle),
          autosave_(w.autosave),
          save_director_(w.save_director),
          menu_focus_(w.menu_focus),
          fatal_cell_(w.fatal),
          main_stop_(w.main_stop) {
        ctx_.keys = infra::OptRef<KeyDecoder>{decoder_};
        ctx_.clock = infra::OptRef<const os::IClock>{clock};
        ctx_.launches.browser = infra::OptRef<BrowserLaunch>{launch_};
        ctx_.launches.script = infra::OptRef<ScriptLaunch>{script_launch_};
        ctx_.launches.confirm = infra::OptRef<ConfirmLaunch>{confirm_launch_};
        ctx_.launches.entry = infra::OptRef<TextEntryLaunch>{entry_launch_};
        ctx_.launches.reader = infra::OptRef<ReaderLaunch>{reader_launch_};
        ctx_.launches.document = infra::OptRef<DocumentLaunch>{document_launch_};
        ctx_.first_boot = infra::OptRef<FirstBootNotice>{first_boot_};
        ctx_.find = infra::OptRef<FindEntry>{find_entry_};
        ctx_.slot_starts = infra::OptRef<SlotStarts>{slot_starts_};
        ctx_.indicators = infra::OptRef<const IndicatorBoard>{board_};
        ctx_.joymap = ends.joymap;
        ctx_.storage = infra::OptRef<const IBrowseSource>{w.browse};
        ctx_.link_tx = infra::OptRef<app::LinkTxChannel<SeatTag::Ui>>{ui_tx_};
        ctx_.front_end_bg = infra::OptRef<FrontEndBackground>{front_end_};

        if (hd_)
            model_.follow_hd_presence(app::hd::HdPresence::pending(), ctx_);
    }

    UiRound(const UiRound&) = delete;
    UiRound& operator=(const UiRound&) = delete;

    [[nodiscard]] app::UiRoundEdge round(app::UiPassWork work) override {
        TASTY_SEAT_BODY(UiRound);
        return compose_(work);
    }

    void publish_edges(const app::UiRoundEdge& edge) override {
        TASTY_SEAT_BODY(UiRound);
        publish_edges_(edge);
    }

    void tick(app::UiPassWork work = {}) { publish_edges_(compose_(work)); }

    IndicatorBoard& board() noexcept { return board_; }

    const IndicatorBoard& board() const noexcept { return board_; }

    MenuModel& model() noexcept { return model_; }

    const MenuModel& model() const noexcept { return model_; }

    const LoadWatch& loads() const noexcept { return loads_; }

    OsdRenderer& renderer() noexcept { return renderer_; }

    KeyDecoder& decoder() noexcept { return decoder_; }

    PageContext& context() noexcept { return ctx_; }

    using Result = bool;
    bool on(const proto::LinkEvent::ButtonLevel& b) noexcept;
    bool on(const proto::LinkEvent::OsdMask& m) noexcept;
    bool on(const proto::LinkEvent::PolledWord& w);

    void on(const app::input::RawKeyEdge& edge) noexcept override;
    bool misrouted(const proto::LinkEvent& m) noexcept;

    infra::Tally link_event_misrouted() const noexcept { return link_event_misrouted_; }

    const app::InfoDecoder& info_decoder() const noexcept { return info_; }

    infra::Tally host_samples() const noexcept { return samples_; }

    struct HeaderFacts {
        TASTY_SEAT_EXEMPT(component);
        infra::OptRef<const ConnectViews> connect{};
        bool bt_pairing = false;
        os::KernelRt kernel = os::KernelRt::Unknown;
        bool changes_pending = false;
        bool core_unsaved = false;
        bool alt_ini = false;
        proto::OsdMask sdram{};
        app::hd::HdClockText clock{};
        app::IndicatorSet indicators{};
    };

    [[nodiscard]] static app::hd::HdStatusSlots header_slots(const HeaderFacts& facts) noexcept;

    [[nodiscard]] static svc::MenuConfirm confirm_face(const PageContext& ctx);

    static constexpr std::chrono::seconds kHeaderClockTick{1};

    void boot_witness() override;

    void settle() noexcept override;
    void forget_cells() noexcept override;
    bool take_link(const proto::LinkEvent& ev) noexcept override;

    infra::Tally ticks() const noexcept { return ticks_; }

    infra::Tally pumps() const noexcept { return pumps_; }

    infra::Tally keys_drained() const noexcept { return keys_drained_; }

    infra::Tally tx_drops() const noexcept { return ui_tx_drops_; }

    infra::Tally visibility_publishes() const noexcept { return vis_pubs_; }

    const PanelButtons& buttons() const noexcept { return buttons_; }

    static constexpr std::chrono::milliseconds kOsdLongPress = PanelButtons::kOsdLongPress;
    static constexpr std::chrono::milliseconds kUserLongPress = PanelButtons::kUserLongPress;

    static constexpr std::chrono::milliseconds kRescueHold{6000};

    infra::Tally button_injections() const noexcept { return button_injects_; }

    infra::Tally bt_route_refusals() const noexcept { return bt_route_refusals_; }

    infra::Tally user_resets_asked() const noexcept { return user_resets_asked_; }

    infra::Tally user_reset_refusals() const noexcept { return user_reset_refusals_; }

    infra::Tally rescue_holds() const noexcept { return rescue_holds_; }

    infra::Tally rescue_refusals() const noexcept { return rescue_refusals_; }

    [[nodiscard]] std::optional<app::hd::HdRendererFault> hd_fatal() const noexcept {
        return fatal_taken_;
    }

private:
    [[nodiscard]] app::UiRoundEdge compose_(app::UiPassWork work);

    struct Pass;

    void run_(UiPassStep::Step step, Pass& pass);

    [[nodiscard]] bool take_notices_();

    [[nodiscard]] bool post_servant_(const app::ServantNoticeRecord& record, infra::Tally& told);

    void list_nic_refusal_();

    void show_tape_();
    void fire_menu_hold_(Pass& pass);
    void spend_boot_hold_(Pass& pass);
    void wake_(Pass& pass);
    void pump_settings_(const Pass& pass);
    void pump_(Pass& pass);
    void round_front_end_();
    void follow_ini_();
    void round_idle_clock_(Pass& pass);
    void round_loads_(const Pass& pass);
    void tick_hd_();
    [[nodiscard]] app::UiRoundEdge edge_(const Pass& pass) const;
    void publish_edges_(const app::UiRoundEdge& edge);
    [[nodiscard]] bool publish_visibility(proto::LinkOp::OsdShow show, proto::OsdTarget target);

    void publish_focus_(std::optional<proto::LinkOp::OsdShow> published_show);
    void publish_page_record();

    [[nodiscard]] bool terminal_owns_keys_() const noexcept;

    [[nodiscard]] bool console_view_up_() const noexcept;

    [[nodiscard]] bool host_board_(os::RawMonotonicClock::time_point now);

    void tick_autosave_(os::RawMonotonicClock::time_point now);

    [[nodiscard]] std::optional<app::InfoPlane> info_plane_() const noexcept;

    struct PublishOnExit {

        TASTY_SEAT_RESIDENT(Ui);
        UiRound* self;

        ~PublishOnExit() { self->publish_page_record(); }
    };

    bool poll_buttons(const app::UiPassWork& work);

    [[nodiscard]] bool apply_acts_(PanelButtons::Acts acts);
    [[nodiscard]] bool apply_act_(PanelButtons::Act act);
    void ask_user_reset_();
    void ask_reset_(proto::ResetEdge edge);

    void begin_rescue_();

    [[nodiscard]] app::hd::HdPresenceFacts hd_facts_() const;

    [[nodiscard]] app::hd::HdPresence hd_presence_() const;

    [[nodiscard]] bool hd_switchable_() const;

    void watch_hd_faults_(os::RawMonotonicClock::time_point now);

    void take_fatal_(app::hd::HdRendererFault cause);

    PanelButtons buttons_{};
    infra::Tally button_injects_{};
    infra::Tally bt_route_refusals_{};
    infra::Tally user_resets_asked_{};
    infra::Tally user_reset_refusals_{};

    MenuKeyHold menu_hold_{};
    infra::Tally rescue_holds_{};
    infra::Tally rescue_refusals_{};

    MenuModel& model_;
    IndicatorBoard board_{};
    OsdRenderer renderer_;
    KeyDecoder decoder_;
    BrowserLaunch launch_{};
    ScriptLaunch script_launch_{};
    ConfirmLaunch confirm_launch_{};
    TextEntryLaunch entry_launch_{};
    ReaderLaunch reader_launch_{};
    DocumentLaunch document_launch_{};
    FirstBootNotice first_boot_{};
    FindEntry find_entry_{};
    SlotStarts slot_starts_{};
    PageContext& ctx_;
    app::input::KeyFocusCell& key_focus_;
    const app::CoreInputBinding& binding_;

    infra::OptRef<app::hd::HdOsdScreen> hd_{};

    infra::OptRef<const app::VideoPump> video_{};
    infra::OptRef<const app::HpsFramebuffer> fb_{};
    infra::OptRef<const app::IOutputGeometry> output_{};
    app::LinkTxChannel<SeatTag::Ui>& ui_tx_;
    infra::Tally ui_tx_drops_{};
    infra::Tally link_event_misrouted_{};

    bool boot_rescue_ = false;
    const os::IClock& clock_;
    IHostSampler& sampler_;
    IOsdVisibleFile& osd_file_;
    app::InfoDecoder info_;
    infra::OptRef<const app::InfoNoticeCell> info_notices_;
    app::InfoNoticeCell::Reader info_notice_reader_{};
    app::InfoNotice info_notice_{};

    infra::OptRef<const app::CoreNoticeCell> core_notice_;
    app::CoreNoticeCell::Reader core_notice_reader_{};
    app::CoreNotice core_notice_record_{};
    infra::OptRef<const app::DiskNoticeCell> disk_notices_;
    app::DiskNoticeCell::Reader disk_notice_reader_{};
    infra::Tally disk_told_{};
    infra::OptRef<const app::CartNoticeCell> cart_notices_;
    app::CartNoticeCell::Reader cart_notice_reader_{};
    infra::Tally cart_told_{};
    infra::OptRef<const app::TapeCell> tape_;
    infra::OptRef<const svc::NicStatusCell> nic_;
    svc::NicStatusCell::Reader nic_reader_{};
    infra::Tally nic_told_{};
    infra::OptRef<app::recents::UiWriteLane> writes_;

    const app::IdleKnobsCell& idle_;
    const app::IniCell& ini_;

    std::string ini_name_{};
    infra::CellGen ini_name_gen_{};

    bool alt_ini_ = false;

    os::Deadline header_clock_due_ = os::Deadline::immediate();
    infra::Tally samples_{};
    proto::LinkOp::OsdShow last_show_ = proto::LinkOp::OsdShow::Off;
    proto::OsdTarget last_target_ = proto::OsdTarget::All;
    bool last_dark_ = false;

    app::input::KeyFocus last_focus_ = app::input::KeyFocus::Core;
    bool vis_unlatched_ = false;
    infra::Tally ticks_{};
    infra::Tally pumps_{};
    infra::Tally keys_drained_{};
    infra::Tally vis_pubs_{};
    app::UiPageCell& page_cell_;

    FrontEndBackground front_end_;
    FrontEndConsoleFlag console_flag_{};

    FrontEndIdleClock idle_clock_{};

    LoadWatch loads_{};

    infra::OptRef<const app::AutosaveKnobsCell> autosave_{};
    infra::OptRef<const app::SaveDirectorCell> save_director_{};

    infra::OptRef<app::MenuFocusCell> menu_focus_{};
    std::optional<bool> last_menu_focus_{};

    infra::OptRef<app::hd::HdFatalCell> fatal_cell_{};
    infra::OptRef<xthread::WakeFlag> main_stop_{};
    std::optional<app::hd::HdRendererFault> fatal_taken_{};
    AutosaveClock autosave_clock_{};
};

}
