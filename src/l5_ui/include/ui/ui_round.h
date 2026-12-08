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
#include "infra/prelude.h"
#include "proto/link_event.h"
#include "ui/autosave_clock.h"
#include "ui/browser_launch.h"
#include "ui/confirm_launch.h"
#include "ui/text_entry_launch.h"
#include "ui/front_end_background.h"
#include "ui/front_end_idle_clock.h"
#include "ui/indicator_board.h"
#include "ui/key_decoder.h"
#include "ui/load_watch.h"
#include "ui/menu_model.h"
#include "ui/navigator.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/script_launch.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"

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

        infra::OptRef<app::hd::HdOsdScreen> hd{};

        infra::OptRef<app::recents::UiWriteLane> writes{};

        infra::OptRef<const app::VideoPump> video{};
        infra::OptRef<const app::HpsFramebuffer> fb{};

        infra::OptRef<const app::IOutputGeometry> output{};

        infra::OptRef<const app::AutosaveKnobsCell> autosave{};
        infra::OptRef<const app::SaveDirectorCell> save_director{};

        infra::OptRef<app::MenuFocusCell> menu_focus{};

        infra::OptRef<const app::InfoNoticeCell> info_notices{};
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
          writes_(w.writes),
          idle_(w.idle),
          ini_(w.ini),
          front_end_(w.idle),
          autosave_(w.autosave),
          save_director_(w.save_director),
          menu_focus_(w.menu_focus) {
        ctx_.keys = infra::OptRef<KeyDecoder>{decoder_};
        ctx_.clock = infra::OptRef<const os::IClock>{clock};
        ctx_.launches.browser = infra::OptRef<BrowserLaunch>{launch_};
        ctx_.launches.script = infra::OptRef<ScriptLaunch>{script_launch_};
        ctx_.launches.confirm = infra::OptRef<ConfirmLaunch>{confirm_launch_};
        ctx_.launches.entry = infra::OptRef<TextEntryLaunch>{entry_launch_};
        ctx_.joymap = ends.joymap;
        ctx_.storage = infra::OptRef<const IBrowseSource>{w.browse};
        ctx_.link_tx = infra::OptRef<app::LinkTxChannel<SeatTag::Ui>>{ui_tx_};
        ctx_.front_end_bg = infra::OptRef<FrontEndBackground>{front_end_};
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

    std::uint32_t link_event_misrouted() const noexcept { return link_event_misrouted_; }

    const app::InfoDecoder& info_decoder() const noexcept { return info_; }

    std::uint32_t host_samples() const noexcept { return samples_; }

    void boot_witness() override;

    void settle() noexcept override;

    void forget_cells() noexcept override {
        TASTY_SEAT_BODY(UiRound);
        model_.forget_cells();
    }

    bool take_link(const proto::LinkEvent& ev) noexcept override;

    std::uint32_t ticks() const noexcept { return ticks_; }

    std::uint32_t pumps() const noexcept { return pumps_; }

    std::uint32_t keys_drained() const noexcept { return keys_drained_; }

    std::uint32_t tx_drops() const noexcept { return ui_tx_drops_; }

    std::uint32_t visibility_publishes() const noexcept { return vis_pubs_; }

    const app::UiPageCell& page_cell() const noexcept { return page_cell_; }

    static constexpr std::chrono::milliseconds kOsdLongPress{3000};

    static constexpr std::chrono::milliseconds kOsdClassicHold{1000};
    static constexpr std::chrono::milliseconds kUserLongPress{1500};

    static constexpr std::chrono::milliseconds kCorePopLead{1000};

    std::uint32_t button_edges() const noexcept { return button_edges_; }

    std::uint32_t button_longpresses() const noexcept { return button_longs_; }

    std::uint32_t button_levels() const noexcept { return button_levels_; }

    std::chrono::milliseconds last_hold() const noexcept { return last_hold_; }

    std::uint32_t button_classic_opens() const noexcept { return button_classic_opens_; }

    std::uint32_t button_injections() const noexcept { return button_injects_; }

    std::uint32_t bt_route_refusals() const noexcept { return bt_route_refusals_; }

    std::uint32_t button_core_resets() const noexcept { return button_core_resets_; }

    std::uint32_t user_resets_asked() const noexcept { return user_resets_asked_; }

    std::uint32_t user_reset_refusals() const noexcept { return user_reset_refusals_; }

private:
    [[nodiscard]] app::UiRoundEdge compose_(app::UiPassWork work);
    void publish_edges_(const app::UiRoundEdge& edge);
    [[nodiscard]] bool publish_visibility(proto::LinkOp::OsdShow show, proto::OsdTarget target);

    void publish_focus_(std::optional<proto::LinkOp::OsdShow> published_show);
    void publish_page_record();

    [[nodiscard]] bool terminal_owns_keys_() const noexcept;

    [[nodiscard]] bool host_board_(os::RawMonotonicClock::time_point now);

    void tick_autosave_(os::RawMonotonicClock::time_point now);

    [[nodiscard]] std::optional<app::InfoPlane> info_plane_() const noexcept;

    struct PublishOnExit {

        TASTY_SEAT_RESIDENT(Ui);
        UiRound* self;

        ~PublishOnExit() { self->publish_page_record(); }
    };

    bool poll_buttons(bool link_work);
    void ask_user_reset_();

    struct ButtonMachine {
        TASTY_SEAT_EXEMPT(component);

        bool press_edge(
            bool level,
            os::RawMonotonicClock::time_point now,
            std::chrono::milliseconds hold
        ) noexcept {
            if (!level || last_)
                return false;
            long_at_ = now + hold;
            pressed_at_ = now;
            return true;
        }

        bool long_ready(bool level, os::RawMonotonicClock::time_point now) noexcept {
            if (!level || consumed_ || now < long_at_)
                return false;
            consumed_ = true;
            return true;
        }

        [[nodiscard]] std::optional<std::chrono::nanoseconds> release_hold(
            bool level,
            os::RawMonotonicClock::time_point now
        ) const noexcept {
            if (level || !last_)
                return std::nullopt;
            return now - pressed_at_;
        }

        [[nodiscard]] bool consumed() const noexcept { return consumed_; }

        void sit_out() noexcept {
            last_ = true;
            consumed_ = true;
        }

        void adopt_press(
            os::RawMonotonicClock::time_point now,
            std::chrono::milliseconds hold
        ) noexcept {
            last_ = true;
            pressed_at_ = now;
            long_at_ = now + hold;
            adopted_ = true;
        }

        [[nodiscard]] bool adopted() const noexcept { return adopted_; }

        void end_sample(bool level) noexcept {
            if (!level) {
                consumed_ = false;
                adopted_ = false;
            }
            last_ = level;
        }

    private:
        bool last_ = false;
        bool consumed_ = false;
        bool adopted_ = false;
        os::RawMonotonicClock::time_point long_at_{};

        os::RawMonotonicClock::time_point pressed_at_{};
    };

    ButtonMachine osd_btn_{};
    ButtonMachine user_btn_{};
    app::CoreEdgeSeq core_edges_seen_{};
    std::uint32_t button_core_resets_ = 0;
    std::uint32_t button_edges_ = 0;
    std::uint32_t button_longs_ = 0;
    std::uint32_t button_levels_ = 0;
    std::chrono::milliseconds last_hold_{0};
    std::uint32_t button_classic_opens_ = 0;
    std::uint32_t button_injects_ = 0;

    infra::Tally button_actions_{};
    std::uint32_t bt_route_refusals_ = 0;
    std::uint32_t user_resets_asked_ = 0;
    std::uint32_t user_reset_refusals_ = 0;
    bool user_release_pending_ = false;

    MenuModel& model_;
    IndicatorBoard board_{};
    OsdRenderer renderer_;
    KeyDecoder decoder_;
    BrowserLaunch launch_{};
    ScriptLaunch script_launch_{};
    ConfirmLaunch confirm_launch_{};
    TextEntryLaunch entry_launch_{};
    PageContext& ctx_;
    app::input::KeyFocusCell& key_focus_;
    const app::CoreInputBinding& binding_;

    infra::OptRef<app::hd::HdOsdScreen> hd_{};

    infra::OptRef<const app::VideoPump> video_{};
    infra::OptRef<const app::HpsFramebuffer> fb_{};
    infra::OptRef<const app::IOutputGeometry> output_{};
    app::LinkTxChannel<SeatTag::Ui>& ui_tx_;
    std::uint32_t ui_tx_drops_ = 0;
    std::uint32_t link_event_misrouted_ = 0;
    bool osd_held_ = false;
    os::RawMonotonicClock::time_point osd_rose_at_{};
    bool user_held_ = false;

    bool boot_core_seen_ = false;
    bool boot_select_ini_ = false;
    const os::IClock& clock_;
    IHostSampler& sampler_;
    IOsdVisibleFile& osd_file_;
    app::InfoDecoder info_;
    infra::OptRef<const app::InfoNoticeCell> info_notices_;
    app::InfoNoticeCell::Reader info_notice_reader_{};
    app::InfoNotice info_notice_{};
    infra::OptRef<app::recents::UiWriteLane> writes_;

    const app::IdleKnobsCell& idle_;
    const app::IniCell& ini_;

    std::string ini_name_{};
    infra::CellGen ini_name_gen_{};
    std::uint32_t samples_ = 0;
    proto::LinkOp::OsdShow last_show_ = proto::LinkOp::OsdShow::Off;
    proto::OsdTarget last_target_ = proto::OsdTarget::All;

    app::input::KeyFocus last_focus_ = app::input::KeyFocus::Core;
    bool vis_unlatched_ = false;
    std::uint32_t ticks_ = 0;
    std::uint32_t pumps_ = 0;
    std::uint32_t keys_drained_ = 0;
    std::uint32_t vis_pubs_ = 0;
    app::UiPageCell page_cell_{};

    FrontEndBackground front_end_;

    FrontEndIdleClock idle_clock_{};

    LoadWatch loads_{};

    infra::OptRef<const app::AutosaveKnobsCell> autosave_{};
    infra::OptRef<const app::SaveDirectorCell> save_director_{};

    infra::OptRef<app::MenuFocusCell> menu_focus_{};
    std::optional<bool> last_menu_focus_{};
    AutosaveClock autosave_clock_{};
};

}
