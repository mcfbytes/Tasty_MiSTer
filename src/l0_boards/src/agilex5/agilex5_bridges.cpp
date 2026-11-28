// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_bridges.h"

#include <chrono>
#include <cstdio>

#include "hal/board_profile.h"
#include "hal/fact_field.h"
#include "infra/decimal_text.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

Bridges::Bridges(
    const hal::BoardProfile& row,
    FabricReach& reach,
    infra::OptRef<FbScanout> scanout,
    const os::IFbdevProbe& probe,
    const os::IClock& clock,
    os::IDelay& delay,
    os::ISystemReset& reset
) noexcept
    : row_(row),
      reach_(reach),
      scanout_(scanout),
      probe_(probe),
      clock_(clock),
      delay_(delay),
      reset_(reset) {}

Bridges::~Bridges() {
    if (custody_ != Custody::Entered || !scanout_)
        return;
    (void)scanout_->idle();
    scanout_->leave();
    proof_.reset();
}

Ex<void> Bridges::pre_program() {
    TASTY_SEAT_BODY(Bridges);

    if (idled_for_load_)
        tally_.idled_then_failed.add();
    idled_for_load_ = false;
    if (custody_ != Custody::Entered || !scanout_) {
        if (custody() == Custody::Unknown && !told_unknown_) {
            told_unknown_ = true;
            std::fprintf(stderr, "agilex5: loading over a fabric this process never entered\n");
        }
        custody_ = Custody::Unknown;
        return {};
    }
    if (auto idle = scanout_->idle(); !idle) {

        std::fprintf(stderr, "agilex5: the scan-out block did not idle; the load is refused\n");
        return std::unexpected(idle.error());
    }
    last_access_ = clock_.now();
    scanout_->leave();
    proof_.reset();
    custody_ = Custody::Unknown;
    idled_for_load_ = true;
    sleep_quiesce_();
    return {};
}

Bridges::Custody Bridges::custody() const noexcept {
    return reach_.load_record().emptied ? Custody::Empty : custody_;
}

Ex<void> Bridges::post_program() {
    TASTY_SEAT_BODY(Bridges);
    idled_for_load_ = false;

    if (!reach_.load_record().loaded)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    custody_ = Custody::Loaded;
    if (!scanout_)
        return {};
    auto proof = reach_.attest();
    if (!proof) {
        refuse_enter_("attest", proof.error());
        return {};
    }

    const auto facts = probe_.read(row_.video.fb_device);
    if (!facts) {
        refuse_enter_("fbdev probe", facts.error());
        return {};
    }
    if (auto e = scanout_->enter(row_, *proof); !e) {
        refuse_enter_("enter", e.error());
        return {};
    }

    if (auto s = scanout_->show(ScanoutMode{.base = facts->window.start, .mode = facts->mode});
        !s) {
        (void)scanout_->idle();
        scanout_->leave();
        refuse_enter_("show", s.error());
        return {};
    }
    last_access_ = clock_.now();
    proof_.emplace(std::move(*proof));
    custody_ = Custody::Entered;
    return {};
}

Ex<void> Bridges::request_board_reset() {
    TASTY_SEAT_BODY(Bridges);
    if (custody_ == Custody::Entered && scanout_) {
        if (!scanout_->idle()) {
            tally_.reset_idle_timeouts.add();
            std::fprintf(
                stderr,
                "agilex5: WARNING the scan-out block did not idle; rebooting anyway\n"
            );
        }
        scanout_->leave();
        proof_.reset();
        custody_ = Custody::Unknown;
    }
    return reset_.restart();
}

void Bridges::refuse_enter_(const char* step, const Error& e) noexcept {
    tally_.enter_refusals.add();
    std::fprintf(
        stderr,
        "agilex5: the fabric stays unentered after the load (%s: code %s detail %s)\n",
        step,
        infra::DecimalText{infra::errc_code(e.code)}.c_str(),
        infra::DecimalText{e.detail}.c_str()
    );
}

void Bridges::sleep_quiesce_() noexcept {
    const auto loader = row_.program.loader();
    if (!loader)
        return;
    const auto quiesce = loader->quiesce.resolve(
        ERR_SITE(),
        hal::fact_ordinal(hal::FactField::LoadQuiesceMs)
    );
    if (!quiesce)
        return;
    const auto since = clock_.now() - last_access_;
    if (since < *quiesce) {
        delay_.sleep_for(std::chrono::duration_cast<std::chrono::microseconds>(*quiesce - since));
    }
}

}
