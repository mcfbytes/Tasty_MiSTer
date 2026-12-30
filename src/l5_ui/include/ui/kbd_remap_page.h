// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "app/input/capture_hit.h"
#include "app/types.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/deadline.h"
#include "svc/types.h"
#include "ui/kbd_remap_doc.h"
#include "app/map_sources.h"
#include "ui/page.h"

namespace mister::ui {

class ControllerPort;

class KbdRemapPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::chrono::seconds kLeaveHold{1};

    static constexpr std::chrono::milliseconds kMakeWait{100};

    static constexpr std::chrono::milliseconds kRepeatSpan{400};

    enum class Phase : std::uint8_t { Source, Target, Finishing, Clearing };

    KbdRemapPage() = default;
    KbdRemapPage(const KbdRemapPage&) = delete;
    KbdRemapPage& operator=(const KbdRemapPage&) = delete;

    PageId id() const override;
    void on_enter(PageCall& at) override;
    void on_exit(PageCall& at) noexcept override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    PageFacts facts() const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

private:
    enum class Ending : std::uint8_t { Finish, Clear };

    [[nodiscard]] bool leaving() const noexcept {
        return phase_ == Phase::Finishing || phase_ == Phase::Clearing;
    }

    struct Caught {
        svc::EvdevCode code{};
        os::Deadline repeats_end;
        std::optional<os::Deadline> arm_at{};
    };

    void arm_(PageCall& at);
    void rearm_(PageCall& at);
    void disarm_(PageCall& at);
    void poll_(PageCall& at);
    [[nodiscard]] bool is_repeat_(svc::EvdevCode code, const PageView& at) const;
    [[nodiscard]] os::Deadline in_(std::chrono::nanoseconds span, const PageView& at) const;
    void take_source_(const app::input::CaptureHit& hit, PageCall& at);
    void take_target_(svc::EvdevCode code);
    void leave_(Ending how, PageCall& at);

    Phase phase_ = Phase::Source;

    std::optional<app::CaptureToken> token_{};
    std::optional<Caught> caught_{};

    std::optional<app::input::CaptureHit> keyboard_{};
    std::optional<KbdRemapDoc> doc_{};
    svc::EvdevCode from_{};
    bool dirty_ = false;
    os::Deadline leave_at_ = os::Deadline::immediate();
    infra::Tally refusals_{};
};

}
