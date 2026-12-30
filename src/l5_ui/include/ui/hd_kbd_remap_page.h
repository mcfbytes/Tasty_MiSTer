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
        svc::KeyHash device{};
    };

    static constexpr std::chrono::milliseconds kFinishHold{1000};

    enum class Phase : std::uint8_t { Source, Target, Finishing, Done };

    explicit HdKbdRemapPage(Spec spec);
    HdKbdRemapPage(const HdKbdRemapPage&) = delete;
    HdKbdRemapPage& operator=(const HdKbdRemapPage&) = delete;

    PageId id() const override;
    void on_enter(PageCall& at) override;
    void on_exit(PageCall& at) noexcept override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    Transition on_tick(PageCall& at) override;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

protected:
    [[nodiscard]] Face face(const PageView& at) const override;

    [[nodiscard]] bool finished() const noexcept override {
        TASTY_SEAT_BODY(HdKbdRemapPage);
        return phase_ == Phase::Done;
    }

private:
    void arm_(PageCall& at);
    void disarm_(PageCall& at);
    void take_(
        const app::input::CaptureHit& hit,
        os::RawMonotonicClock::time_point now,
        PageCall& at
    );
    [[nodiscard]] bool flush_(PageCall& at);
    Transition leave_(PageCall& at);
    Transition clear_(PageCall& at);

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
