// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "cores/core_grant.h"
#include "cores/core.h"
#include "cores/generic_profile.h"
#include "cores/stream_load.h"
#include "cores/stream_load_host.h"
#include "infra/prelude.h"
#include "proto/link/download_session.h"
#include "infra/seat.h"

namespace mister::cores {

class GenericCore final : public Core {
    TASTY_SEAT_RESIDENT(RT);

public:
    GenericCore(const CoreProfile& p, const HostServices& h) : Core(p, h) {}

    proto::FileSize bytes_sent() const noexcept { return stream_.bytes(); }

    svc::Crc32 tx_crc() const noexcept { return stream_.crc(); }

    infra::Tally transfers() const noexcept { return stream_.transfers(); }

    proto::BlockCount chunks() const noexcept { return stream_.chunks(); }

    infra::Tally mount_refusals() const noexcept { return stream_.mount_refusals(); }

    proto::FioIndexByte last_index() const noexcept { return stream_.last_index(); }

private:
    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;

    proto::FileSize on_last_tx_bytes() const noexcept override { return tx_bytes_of(stream_); }

    svc::Crc32 on_last_tx_crc() const noexcept override { return tx_crc_of(stream_); }

    [[nodiscard]] infra::OptRef<IStreamLoad> on_stream_load() noexcept override {
        return infra::OptRef<IStreamLoad>{stream_};
    }

    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire& wire,
        IoIndex slot,
        const MountedPath& p
    ) override;

    StreamLoadHost stream_;
};

std::unique_ptr<Core> make_generic(const CoreProfile& p, const CoreGrant& g);

}
