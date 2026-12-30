// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "svc/input/advanced_map.h"
#include "svc/input/device_index_maps.h"
#include "svc/types.h"
#include "ui/advanced_doc.h"
#include "ui/chord_run.h"
#include "app/map_sources.h"
#include "ui/page.h"

namespace mister::ui {

class ControllerPort;

class ButtonRemapPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        std::string core;
    };

    static constexpr std::chrono::seconds kLeaveHold{1};

    enum class Phase : std::uint8_t { Source, Target, Finishing, Clearing };

    enum class Reset : std::uint8_t { None, Held, Done };

    explicit ButtonRemapPage(Spec spec);
    ButtonRemapPage(const ButtonRemapPage&) = delete;
    ButtonRemapPage& operator=(const ButtonRemapPage&) = delete;

    PageId id() const override;
    void on_enter(PageCall& at) override;
    void on_exit(PageCall& at) noexcept override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    bool take_user_hold(UserHold hold, PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    PageFacts facts() const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

    [[nodiscard]] Reset reset() const noexcept { return reset_; }

private:
    enum class Ending : std::uint8_t { Finish, Clear };

    [[nodiscard]] bool leaving() const noexcept {
        return phase_ == Phase::Finishing || phase_ == Phase::Clearing;
    }

    void arm_(PageCall& at);

    void name_device_(svc::KeyHash device, PageCall& at);

    void forget_(PageCall& at);
    [[nodiscard]] Transition source_(os::RawMonotonicClock::time_point now, PageCall& at);
    void target_(PageCall& at);
    [[nodiscard]] Transition open_list_(PageCall& at);
    void leave_(Ending how, PageCall& at);

    Spec spec_;
    ChordRun run_{};
    Phase phase_ = Phase::Source;
    Reset reset_ = Reset::None;
    std::optional<app::input::RosterEntry> entry_{};
    std::optional<AdvancedDoc> doc_{};
    svc::input::DeviceIndexMaps numbering_{};
    svc::input::AdvancedCodes from_{};
    os::Deadline leave_at_ = os::Deadline::immediate();
    bool menu_owed_ = false;
    infra::Tally refusals_{};
};

}
