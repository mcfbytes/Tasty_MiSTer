// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "app/input/device_roster.h"
#include "app/types.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "svc/input/gun_point.h"
#include "svc/input/gun_cal.h"
#include "svc/types.h"
#include "ui/hd_prompt_page.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

class ControllerPort;

class HdGunCalPage final : public HdPromptPage {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        infra::OptRef<ControllerPort> port{};
        infra::OptRef<app::recents::UiWriteLane> writes{};
        svc::KeyHash device{};
        std::string core;
    };

    static constexpr std::chrono::milliseconds kSavedShown{1000};

    enum class Phase : std::uint8_t { TopLeft, BottomRight, Saved, Done };

    explicit HdGunCalPage(Spec spec);
    ~HdGunCalPage() override;
    HdGunCalPage(const HdGunCalPage&) = delete;
    HdGunCalPage& operator=(const HdGunCalPage&) = delete;

    PageId id() const override;
    void on_enter(PageContext& ctx) override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

protected:
    [[nodiscard]] Face face() const override;

    [[nodiscard]] bool finished() const noexcept override {
        TASTY_SEAT_BODY(HdGunCalPage);
        return phase_ == Phase::Done;
    }

private:
    void widen_(svc::input::GunPoint aim) noexcept;
    void corner_(svc::input::GunPoint aim, os::RawMonotonicClock::time_point now);
    Transition leave_();
    Transition reset_();

    Spec spec_;
    std::optional<app::input::RosterEntry> entry_{};
    std::optional<app::CaptureToken> token_{};
    std::optional<svc::input::GunPoint> top_left_{};
    std::optional<svc::input::GunPoint> aim_{};
    std::optional<os::RawMonotonicClock::time_point> saved_at_{};
    std::optional<svc::input::GunCal> seen_{};
    bool was_down_ = false;
    Phase phase_ = Phase::TopLeft;
    std::string device_;
    std::string last_;
};

}
