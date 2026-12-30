// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "app/core_mode_cell.h"
#include "app/display_id.h"
#include "app/event.h"
#include "app/key_map_latch.h"
#include "app/owner_io.h"
#include "app/trial.h"
#include "app/ui_request.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/conf_switches.h"

namespace mister::app {

class CoreIni;
class SettingsWriter;

class LiveApply final {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Wiring {
        const CoreModeCell& core_mode;
        const os::IClock& clock;

        infra::OptRef<const DisplayIdCell> display_id{};
    };

    struct With {
        CoreIni& ini;
        SettingsWriter& writer;
        OwnerIo& io;
        bool genlock = false;
        bool front_end = false;
    };

    explicit LiveApply(const Wiring& w) noexcept;
    LiveApply(const LiveApply&) = delete;
    LiveApply& operator=(const LiveApply&) = delete;

    void bound(proto::ConfSwitches sent) noexcept;
    void unbound() noexcept;

    void on(const UiRequest::TrialSetting& req, const UiRequest::Head& head, const With& with);
    void on(const UiRequest::TrialEnd& req, const UiRequest::Head& head, const With& with);
    void on(const UiRequest::Rescue& req, const UiRequest::Head& head, const With& with);

    void after_write(const With& with);

    void tick(const With& with);

    [[nodiscard]] std::optional<os::Deadline> next_due(const CoreIni& ini) const noexcept;

    [[nodiscard]] bool take_reload_owed() noexcept;

    void owe_reload() noexcept;

    static constexpr std::chrono::milliseconds kKeyMapRetry{1};

private:
    void send_key_map_(const With& with);

    void apply_overlay_(const With& with);

    void end_trial_(TrialAnswer answer, CorrelationTag tag, const With& with);

    [[nodiscard]] bool direct_video_in_force_(const CoreIni& ini) const noexcept;
    void on_safe_picture_(CorrelationTag tag, const With& with);
    void on_rescue_write_(RescueAct act, CorrelationTag tag, const With& with);
    static void answer_(
        svc::SettingId id,
        TrialAnswer answer,
        CorrelationTag tag,
        OwnerIo& io
    ) noexcept;
    static void answer_(
        RescueAct act,
        RescueVerdict verdict,
        CorrelationTag tag,
        OwnerIo& io
    ) noexcept;

    const CoreModeCell& core_mode_;
    const os::IClock& clock_;
    KeyMapLatch key_map_{};
    CoreModeCell::Reader core_mode_reader_{};
    infra::OptRef<const DisplayIdCell> display_id_{};
    DisplayIdCell::Reader display_id_reader_{};
    svc::SettingId trial_id_ = svc::SettingId::kCount;
    CorrelationTag trial_tag_{};
    bool key_map_owed_ = false;
    bool reload_owed_ = false;
};

}
