// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

#include "app/conf_str_cell.h"
#include "app/event.h"
#include "app/event_sink.h"
#include "handoff_root.h"
#include "ui/osd_visible_file.h"
#include "ui/ui_round.h"
#include "infra/prelude.h"
#include "hal/thread_map.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::ui {
class EventTrace;
class MenuModel;
struct PageContext;
}

namespace mister::app {
class IdentityLatch;
class CoreInputBinding;
class MglPump;
class VideoPump;
}

namespace mister::os {
class ProcessTitle;
}

namespace mister::fw {

class ApiDesk;

class UiSink : public app::IEventSink, public ui::IOsdVisibleFile {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr SeatTag kSeat = SeatTag::Ui;

    struct Wiring {
        ui::MenuModel& menu;
        ui::PageContext& ctx;
        ui::EventTrace& trace;
        app::MglPump& mgl;
        app::VideoPump& video;

        app::CoreInputBinding& input;

        const app::IdentityLatch& identity;

        const app::ConfStrCell& conf_str;

        const char* tmp_root = kHandoffRoot;

        infra::OptRef<os::ProcessTitle> title{};

        infra::OptRef<ApiDesk> api{};
    };

    explicit UiSink(Wiring w) noexcept : w_(std::move(w)) {}

    UiSink(const UiSink&) = delete;
    UiSink& operator=(const UiSink&) = delete;

    void deliver(const app::Event& e) override;

    void deliver_from(const app::Event& e, SeatTag from) override;

    void on(const app::Event::CoreLoaded& a, const app::Event::Head& h);
    void on(const app::Event::SessionFailed& a, const app::Event::Head& h);
    void on(const app::Event::SdActivity& a, const app::Event::Head& h);
    void on(const app::Event::InfoRequest& a, const app::Event::Head& h);
    void on(const app::Event::ProgressUpdate& a, const app::Event::Head& h);
    void on(const app::Event::RequestRefused& a, const app::Event::Head& h);
    void on(const app::Event::ConfStrOnlySession& a, const app::Event::Head& h);
    void on(const app::Event::SessionAdvisory& a, const app::Event::Head& h);
    void on(const app::Event::SessionEnded& a, const app::Event::Head& h);
    void on(const app::Event::RamImageDeclined& a, const app::Event::Head& h);
    void on(const app::Event::RequestDone& a, const app::Event::Head& h);
    void on(const app::Event::MountRefused& a, const app::Event::Head& h);
    void on(const app::Event::LoadForecast& a, const app::Event::Head& h);
    void on(const app::Event::SettingWritten& a, const app::Event::Head& h);
    void on(const app::Event::HostEdited& a, const app::Event::Head& h);
    void on(const app::Event::TrialAnswered& a, const app::Event::Head& h);
    void on(const app::Event::RescueAnswered& a, const app::Event::Head& h);

    void misrouted(const app::Event& e) noexcept;

    [[nodiscard]] infra::Tally event_misrouted() const noexcept { return event_misrouted_; }

    [[nodiscard]] infra::Tally corename_failures() const noexcept { return corename_failures_; }

    void set_log_file_entry(bool on) noexcept { log_file_entry_ = on; }

    void set_screenshot_info(bool on) noexcept { screenshot_info_ = on; }

    void on_visible(bool on) override;

private:
    void stamp_core_identity(bool front_end);
    void publish_conf_str();
    void session_over_(const app::Event::Head& h);

    Wiring w_;

    app::ConfStrText conf_text_{};
    infra::Tally corename_writes_{};
    infra::Tally corename_failures_{};
    bool log_file_entry_ = false;
    bool screenshot_info_ = true;
    infra::Tally osd_visible_failures_{};
    infra::Tally event_misrouted_{};
};

}
