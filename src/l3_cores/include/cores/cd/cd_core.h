// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "cores/cd/cd_drive.h"
#include "cores/cd_diagnostics.h"
#include "cores/cd/cd_engine.h"
#include "cores/cd/cd_engine_stats.h"
#include "cores/cd_flow.h"
#include "cores/cd/cd_profile.h"
#include "cores/cd_service_rows.h"
#include "cores/core.h"
#include "cores/stream_load.h"
#include "cores/stream_tx_record.h"
#include "cores/file_tx.h"
#include "cores/nvram_store.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "svc/disc/disc_read_service.h"
#include "infra/seat.h"

namespace mister::cores::cd {

class CdCore : public Core, public IStreamLoad, public IStagingCore, public ICdServiceRows {
    TASTY_SEAT_RESIDENT(RT);

public:
    CdCore(const CoreProfile& profile, const CdProfile& cd, const HostServices& host);

    const CdProfile& cd_profile() const noexcept { return drive_.cd_profile(); }

    CdDrive& drive() noexcept { return drive_; }

    CdEngine* engine() noexcept { return drive_.engine(); }

    [[nodiscard]] const CdEngine* engine() const noexcept { return drive_.engine(); }

    [[nodiscard]] const svc::disc::DiscGeometry& geometry() const noexcept {
        return drive_.geometry();
    }

    [[nodiscard]] Ex<MountState> mount_disc(
        proto::link::Wire& wire,
        std::string_view path
    ) override;

    void set_region(proto::RegionCode region) override {
        TASTY_SEAT_BODY(CdCore);
        drive_.set_region(region);
    }

    [[nodiscard]] Ex<void> deferred_reset() override {
        TASTY_SEAT_BODY(CdCore);
        return drive_.deferred_reset();
    }

    [[nodiscard]] Ex<void> stage_disc_payload(
        proto::link::Wire& wire,
        const proto::LinkOp::StageDiscPayload& op
    ) override {
        TASTY_SEAT_BODY(CdCore);
        return drive_.stage_disc_payload(wire, op, host().bulk);
    }

    StagePlan stage_plan() noexcept override {
        TASTY_SEAT_BODY(CdCore);
        return {.game_id = drive_.geometry().identity.id};
    }

    void service_command_edge(proto::link::Wire& wire) noexcept override {
        TASTY_SEAT_BODY(CdCore);
        drive_.service_command_edge(wire, host().bulk);
    }

    void service_tick(proto::link::Wire& wire) noexcept override {
        TASTY_SEAT_BODY(CdCore);
        drive_.service_tick(wire, host().bulk);
    }

    infra::Tally wire_faults() const noexcept { return drive_.wire_faults(); }

    [[nodiscard]] bool cdda_capture_armed() const noexcept { return drive_.cdda_capture_armed(); }

private:
    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;

    void do_retire(proto::link::Wire& wire) noexcept override { drive_.retire(wire); }

    [[nodiscard]] Ex<void> do_reset() override { return drive_.reset(); }

    [[nodiscard]] infra::OptRef<IStagingCore> on_staging_core() noexcept override {
        return infra::OptRef<IStagingCore>{*this};
    }

    [[nodiscard]] infra::OptRef<ICdServiceRows> on_cd_service_rows() noexcept override {
        return infra::OptRef<ICdServiceRows>{*this};
    }

    [[nodiscard]] infra::OptRef<const ICdDiagnostics> on_cd_diagnostics() const noexcept override {
        return infra::OptRef<const ICdDiagnostics>{drive_};
    }

    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire& wire,
        IoIndex slot,
        const MountedPath& p
    ) override;

    [[nodiscard]] Ex<proto::SessionParams> stream_opening(const StreamAsk& ask) override;
    void stream_closed(proto::link::Wire& wire, const StreamLoadEnd& end) noexcept override;

    [[nodiscard]] infra::OptRef<IStreamLoad> on_stream_load() noexcept override {
        return infra::OptRef<IStreamLoad>{*this};
    }

    [[nodiscard]] proto::FileSize on_last_tx_bytes() const noexcept override {
        return tx_bytes_of(tx_);
    }

    [[nodiscard]] svc::Crc32 on_last_tx_crc() const noexcept override { return tx_crc_of(tx_); }

    StreamTxRecord tx_;
    CdDrive drive_;
};

}
