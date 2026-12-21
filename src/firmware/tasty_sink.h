// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/event.h"
#include "app/event_sink.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app {
class IdentityLatch;
class VideoPump;
}

namespace mister::fw {

class TastySink final : public app::IEventSink {
    TASTY_SEAT_RESIDENT(Ui);

public:
    TastySink(app::VideoPump& video, infra::OptRef<const app::IdentityLatch> identity) noexcept
        : video_(video),
          identity_(identity) {}

    TastySink(const TastySink&) = delete;
    TastySink& operator=(const TastySink&) = delete;

    void deliver(const app::Event& e) override;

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

    [[nodiscard]] infra::Tally event_unhandled_drops() const noexcept {
        return event_unhandled_drops_;
    }

private:
    void note_unhandled_() noexcept;

    app::VideoPump& video_;
    infra::OptRef<const app::IdentityLatch> identity_;
    infra::Tally event_misrouted_{};
    infra::Tally event_unhandled_drops_{};
    bool ram_image_said_ = false;
};

}
