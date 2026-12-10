// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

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

class HdAdvancedCapturePage final : public HdPromptPage {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        infra::OptRef<ControllerPort> port{};
        infra::OptRef<app::recents::UiWriteLane> writes{};
        infra::OptRef<const svc::Vfs> files{};
        svc::KeyHash device{};
        svc::AdvancedSlot slot{};
        std::string core;
    };

    static constexpr std::chrono::milliseconds kIdleFinish{1500};

    enum class Phase : std::uint8_t { Chord, Keys, Done };

    explicit HdAdvancedCapturePage(Spec spec);
    ~HdAdvancedCapturePage() override;
    HdAdvancedCapturePage(const HdAdvancedCapturePage&) = delete;
    HdAdvancedCapturePage& operator=(const HdAdvancedCapturePage&) = delete;

    PageId id() const override;
    void on_enter(PageContext& ctx) override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

    [[nodiscard]] const std::vector<svc::EvdevCode>& codes() const noexcept { return codes_; }

protected:
    [[nodiscard]] Face face() const override;

    [[nodiscard]] bool finished() const noexcept override {
        TASTY_SEAT_BODY(HdAdvancedCapturePage);
        return phase_ == Phase::Done;
    }

private:
    void arm_();
    void disarm_();
    void take_(const app::input::CaptureHit& hit, os::RawMonotonicClock::time_point now);

    void close_phase_();
    Transition leave_();

    Spec spec_;
    std::optional<app::input::RosterEntry> entry_{};
    std::optional<AdvancedDoc> doc_{};
    std::optional<app::CaptureToken> token_{};
    std::optional<os::RawMonotonicClock::time_point> last_code_{};
    std::vector<svc::EvdevCode> codes_{};
    std::vector<svc::EvdevCode> chord_{};
    Phase phase_ = Phase::Chord;
    std::string device_;
};

}
