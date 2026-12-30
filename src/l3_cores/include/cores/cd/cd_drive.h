// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "cores/cd_diagnostics.h"
#include "cores/cd/cd_disc_slot.h"
#include "cores/cd/cd_engine.h"
#include "cores/cd/cd_engine_stats.h"
#include "cores/cd/cd_profile.h"
#include "cores/cd/cd_wire_port.h"
#include "cores/core.h"
#include "cores/staging_core.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "proto/image_sink.h"
#include "svc/disc/disc_read_service.h"
#include "svc/disc/disc_rules.h"

namespace mister::cores {
struct CdFlow;
struct MountedPath;
}

namespace mister::cores::cd {

class CdDrive final : public ICdDiagnostics {
    TASTY_SEAT_RESIDENT(RT);

public:
    CdDrive(const CdProfile& cd, const HostServices& host, infra::OptRef<ICoreWindow> window);
    ~CdDrive() override;
    CdDrive(const CdDrive&) = delete;
    CdDrive& operator=(const CdDrive&) = delete;

    [[nodiscard]] Ex<void> adopt(
        proto::link::Wire& wire,
        infra::OptRef<svc::disc::DiscReadService> granted
    );

    void retire(proto::link::Wire& wire) noexcept;

    [[nodiscard]] Ex<void> reset();

    [[nodiscard]] Ex<void> arm_disc(
        const MountedPath& p,
        infra::OptRef<const svc::disc::IDiscRules> rules = {}
    );

    [[nodiscard]] Ex<void> eject_for_cart();

    const CdProfile& cd_profile() const noexcept { return cd_; }

    CdEngine* engine() noexcept { return engine_.get(); }

    [[nodiscard]] const CdEngine* engine() const noexcept { return engine_.get(); }

    [[nodiscard]] const svc::disc::DiscGeometry& geometry() const noexcept {
        return slot_.geometry();
    }

    infra::Tally wire_faults() const noexcept { return port_.wire_faults(); }

    [[nodiscard]] bool cdda_capture_armed() const noexcept { return port_.cdda_capture_armed(); }

    void service_command_edge(proto::link::Wire& wire, proto::IImageSink& sink) noexcept;
    void service_tick(proto::link::Wire& wire, proto::IImageSink& sink) noexcept;

    [[nodiscard]] std::optional<svc::disc::DiscCounters> disc_counters() const noexcept override;
    [[nodiscard]] std::optional<CdFlow> cd_flow() const noexcept override;

    [[nodiscard]] Ex<MountState> disc_mount_state();
    [[nodiscard]] Ex<void> stage_disc_payload(
        proto::link::Wire& wire,
        const proto::LinkOp::StageDiscPayload& facts,
        proto::IImageSink& sink
    );
    void set_region(proto::RegionCode region);
    [[nodiscard]] Ex<void> deferred_reset();

private:
    [[nodiscard]] infra::OptRef<CdEngine> engine_ref_() noexcept {
        return engine_ ? infra::OptRef<CdEngine>{*engine_} : infra::OptRef<CdEngine>{};
    }

    void tell_ejected_() noexcept;

    const CdProfile& cd_;

    infra::OptRef<xthread::WakeFlag> activity_{};
    CdWirePort port_;
    CdDiscSlot slot_;
    std::unique_ptr<CdEngine> engine_;
};

}
