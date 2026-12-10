// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "app/core_mode_cell.h"
#include "app/display_id.h"
#include "app/event.h"
#include "app/key_map_latch.h"
#include "app/link_tx_channel.h"
#include "app/owner_tally.h"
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
        CoreIni& core_ini;
        SettingsWriter& writer;
        const CoreModeCell& core_mode;
        LinkTxChannel<SeatTag::Main>& link;
        EventQueue<SeatTag::Main>& owner_events;
        OwnerTally& tally;
        const os::IClock& clock;

        infra::OptRef<const DisplayIdCell> display_id{};
    };

    explicit LiveApply(const Wiring& w) noexcept;
    LiveApply(const LiveApply&) = delete;
    LiveApply& operator=(const LiveApply&) = delete;

    void bound(proto::ConfSwitches sent) noexcept;
    void unbound() noexcept;

    void on(const UiRequest::TrialSetting& req, const UiRequest::Head& head);
    void on(const UiRequest::TrialEnd& req, const UiRequest::Head& head);
    void on(const UiRequest::Rescue& req, const UiRequest::Head& head);

    void after_write();

    void tick();

    [[nodiscard]] std::optional<os::Deadline> next_due() const noexcept;

    [[nodiscard]] bool take_reload_owed() noexcept;

    static constexpr std::chrono::milliseconds kKeyMapRetry{1};

private:
    void send_key_map_();

    void apply_overlay_();

    void end_trial_(TrialAnswer answer, CorrelationTag tag);

    [[nodiscard]] bool direct_video_in_force_() const noexcept;
    void on_safe_picture_(CorrelationTag tag);
    void on_rescue_write_(RescueAct act, CorrelationTag tag);
    void answer_(svc::SettingId id, TrialAnswer answer, CorrelationTag tag) noexcept;
    void answer_(RescueAct act, RescueVerdict verdict, CorrelationTag tag) noexcept;

    CoreIni& core_ini_;
    SettingsWriter& writer_;
    const CoreModeCell& core_mode_;
    LinkTxChannel<SeatTag::Main>& link_;
    EventQueue<SeatTag::Main>::Producer owner_events_;
    OwnerTally& tally_;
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
