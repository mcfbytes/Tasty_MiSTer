// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/readiness_watch.h"

namespace mister::app {

std::optional<ReadinessWatch::Next> ReadinessWatch::watch_readiness(SwitchView sw) {
    TASTY_SEAT_BODY(ReadinessWatch);

    if (!recovering_ && fabric_unconfigured()) {
        recover_owed_ = false;
        return std::nullopt;
    }
    if (recover_owed_) {
        if (!sw.standing)
            return recover_session_(sw);
        return std::nullopt;
    }
    if (recovering_)
        return probe_for_recovery_(sw);
    hal::PinLevels lv{};

    if (levels_.sample_into(lv) == 0u)
        return std::nullopt;
    if (lv.core_ready) {
        ready_watch_armed_ = true;
        return std::nullopt;
    }
    if (!ready_watch_armed_)
        return std::nullopt;
    ready_watch_armed_ = false;
    return recover_session_(sw);
}

bool ReadinessWatch::fabric_configured() const noexcept {
    return programmer_.programmed();
}

bool ReadinessWatch::fabric_unconfigured() const noexcept {
    return programmer_.bridges_down() && !load_ok_;
}

ReadinessWatch::Lost ReadinessWatch::recover_session_(SwitchView sw) {

    if (sw.standing) {
        recover_owed_ = !sw.programmed;
        return Lost{};
    }
    recover_owed_ = false;
    tally_.recoveries.add();
    return Lost{.recover = true};
}

std::optional<ReadinessWatch::Next> ReadinessWatch::begin_recovery(bool standing) {
    TASTY_SEAT_BODY(ReadinessWatch);
    recovering_ = true;
    recover_tries_ = 0;

    return probe_for_recovery_({.standing = standing});
}

std::optional<ReadinessWatch::Next> ReadinessWatch::probe_for_recovery_(SwitchView sw) {
    if (fabric_configured()) {

        recovering_ = false;
        return Recovered{.re_ask = !sw.standing};
    }
    recover_polls_.add();
    ++recover_tries_;
    if (readiness_poll_budget_ == 0 || recover_tries_ < readiness_poll_budget_) {
        return std::nullopt;
    }
    recovering_ = false;

    return Reboot{.cold = fabric_unconfigured()};
}

void ReadinessWatch::disarm() noexcept {
    TASTY_SEAT_BODY(ReadinessWatch);
    ready_watch_armed_ = false;
}

void ReadinessWatch::clear_owed() noexcept {
    TASTY_SEAT_BODY(ReadinessWatch);
    recover_owed_ = false;
}

void ReadinessWatch::latch_load_ok(bool ok) noexcept {
    TASTY_SEAT_BODY(ReadinessWatch);
    load_ok_ = ok;
}

}
