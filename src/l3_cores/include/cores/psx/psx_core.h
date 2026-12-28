// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "cores/staging_core.h"
#include "cores/cd_flow.h"
#include "cores/core.h"
#include "cores/psx/psx_sector_map.h"
#include "cores/sector_kick.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/prelude.h"
#include "cores/cd_diagnostics.h"
#include "proto/block_server.h"
#include "svc/disc/disc_read_service.h"

namespace mister::cores::psx {

class PsxCore final : public Core,
                      public IStagingCore,
                      public ISectorKick,
                      public ICdDiagnostics,
                      public proto::IBlockServer {
    TASTY_SEAT_RESIDENT(RT);

public:
    PsxCore(const CoreProfile& profile, const svc::disc::CuePolicy& cue, const HostServices& host)
        : Core(profile, host),
          cue_(cue) {}

    [[nodiscard]] std::optional<svc::disc::DiscCounters> disc_counters() const noexcept override {
        TASTY_SEAT_BODY(PsxCore);
        if (!host().discs)
            return std::nullopt;
        return counters_;
    }

    [[nodiscard]] std::optional<CdFlow> cd_flow() const noexcept override {
        TASTY_SEAT_BODY(PsxCore);
        return std::nullopt;
    }

    [[nodiscard]] const svc::disc::DiscGeometry& geometry() const noexcept { return geom_; }

    [[nodiscard]] std::string_view game_id() const noexcept { return geom_.identity.id.view(); }

    [[nodiscard]] svc::DiscRegion region() const noexcept { return geom_.identity.region; }

    [[nodiscard]] infra::Tally kicks() const noexcept { return kicks_; }

    [[nodiscard]] infra::Tally held_kicks() const noexcept { return held_kicks_; }

    [[nodiscard]] infra::Tally wire_faults() const noexcept { return wire_faults_; }

    [[nodiscard]] Ex<MountState> mount_disc(
        proto::link::Wire& wire,
        std::string_view path
    ) override;
    void set_region(proto::RegionCode region) override;

    [[nodiscard]] Ex<void> deferred_reset() override {
        TASTY_SEAT_BODY(PsxCore);
        return {};
    }

    StagePlan stage_plan() noexcept override {
        TASTY_SEAT_BODY(PsxCore);
        return plan_;
    }

    [[nodiscard]] Ex<void> stage_disc_payload(
        proto::link::Wire& wire,
        const proto::LinkOp::StageDiscPayload& op
    ) override;

    void service_kick(proto::link::Wire& wire) noexcept override;

    proto::SlotAttributes attributes(proto::SlotIndex slot) const override;

    proto::BlockGeometry geometry_for(
        proto::SlotIndex slot,
        proto::Lba lba,
        proto::BlockGeometry wire
    ) const override;

private:
    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;
    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire& wire,
        IoIndex slot,
        const MountedPath& p
    ) override;

    [[nodiscard]] infra::OptRef<IStagingCore> on_staging_core() noexcept override {
        return infra::OptRef<IStagingCore>{*this};
    }

    [[nodiscard]] infra::OptRef<ISectorKick> on_sector_kick() noexcept override {
        return infra::OptRef<ISectorKick>{*this};
    }

    [[nodiscard]] infra::OptRef<proto::IBlockServer> on_block_server() noexcept override {
        return infra::OptRef<proto::IBlockServer>{*this};
    }

    [[nodiscard]] infra::OptRef<const ICdDiagnostics> on_cd_diagnostics() const noexcept override {
        return infra::OptRef<const ICdDiagnostics>{*this};
    }

    void clear_mount_() noexcept;
    svc::disc::DiscMountState refresh_disc_() noexcept;

    [[nodiscard]] bool finish_mount_();

    [[nodiscard]] bool copy_in_flight_() const noexcept;

    infra::OptRef<const svc::disc::CuePolicy> cue_;
    svc::disc::DiscCounters counters_{};
    svc::disc::DiscMountState mount_seen_ = svc::disc::DiscMountState::Idle;

    svc::disc::DiscGeometry geom_{};

    FixedStr<1024, StrFit::Reject> image_path_{};

    StagePlan plan_{};

    infra::Tally kicks_{};
    infra::Tally held_kicks_{};
    infra::Tally wire_faults_{};
};

}
