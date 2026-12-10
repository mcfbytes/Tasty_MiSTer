// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "app/input/capture_hit.h"
#include "app/input/device_roster.h"
#include "app/types.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "svc/types.h"
#include "ui/engine_map_docs.h"
#include "ui/hd_prompt_page.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

class ControllerPort;

class HdKbdRemapPage final : public HdPromptPage {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        infra::OptRef<ControllerPort> port{};
        infra::OptRef<app::recents::UiWriteLane> writes{};
        infra::OptRef<const svc::Vfs> files{};
        svc::KeyHash device{};
    };

    static constexpr std::chrono::milliseconds kFinishHold{1000};

    enum class Phase : std::uint8_t { Source, Target, Finishing, Done };

    explicit HdKbdRemapPage(Spec spec);
    ~HdKbdRemapPage() override;
    HdKbdRemapPage(const HdKbdRemapPage&) = delete;
    HdKbdRemapPage& operator=(const HdKbdRemapPage&) = delete;

    PageId id() const override;
    void on_enter(PageContext& ctx) override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

protected:
    [[nodiscard]] Face face() const override;

    [[nodiscard]] bool finished() const noexcept override {
        TASTY_SEAT_BODY(HdKbdRemapPage);
        return phase_ == Phase::Done;
    }

private:
    void arm_();
    void disarm_();
    void take_(const app::input::CaptureHit& hit, os::RawMonotonicClock::time_point now);
    [[nodiscard]] bool flush_();
    Transition leave_();
    Transition clear_();

    Spec spec_;
    std::optional<app::input::RosterEntry> entry_{};
    std::optional<KbdRemapDoc> doc_{};
    std::optional<app::CaptureToken> token_{};
    std::optional<os::RawMonotonicClock::time_point> finish_at_{};
    svc::EvdevCode from_{};
    bool dirty_ = false;
    Phase phase_ = Phase::Source;
    std::string device_;
    std::string last_;
};

}
