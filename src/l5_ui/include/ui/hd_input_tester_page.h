// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>
#include <string>

#include "app/hd/canvas_model.h"
#include "app/input/capture_frame.h"
#include "app/types.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "svc/types.h"
#include "ui/page.h"

namespace mister::ui {

class ControllerPort;

class HdInputTesterPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        svc::KeyHash device{};
        svc::Deadzone deadzone{};
    };

    static constexpr std::chrono::milliseconds kLeaveHold{1000};

    static constexpr std::chrono::seconds kIdle{30};

    explicit HdInputTesterPage(Spec spec);
    HdInputTesterPage(const HdInputTesterPage&) = delete;
    HdInputTesterPage& operator=(const HdInputTesterPage&) = delete;

    PageId id() const override;
    void on_enter(PageCall& at) override;
    void on_exit(PageCall& at) noexcept override;
    bool walk(PageWalk& out, const PageView& at) const override;
    bool describe(app::hd::PageDescription& out, const PageView& at) const override;

    Transition handle(const UiEvent& ev, PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    PageFacts facts() const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] app::hd::CanvasModel canvas(const PageView& at) const;

    [[nodiscard]] static app::hd::CanvasModel canvas_of(
        const app::input::CaptureFrame& frame,
        app::input::AxisLevel ring
    );

    [[nodiscard]] static app::input::AxisLevel ring_of(svc::Deadzone deadzone) noexcept;

private:
    [[nodiscard]] const app::input::CaptureFrame* live_frame_(const PageView& at) const noexcept;
    Transition leave_(PageCall& at);

    Spec spec_;
    std::optional<app::CaptureToken> token_{};
    std::optional<os::RawMonotonicClock::time_point> menu_down_{};
    std::optional<app::input::CaptureFrame> seen_{};
    std::optional<os::RawMonotonicClock::time_point> last_move_{};

    std::string device_;
    bool done_ = false;
    infra::Tally refusals_{};
};

}
