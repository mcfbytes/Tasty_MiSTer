// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/mount_reads.h"
#include "cores/remount_asked.h"
#include "ground.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/slot_doors.h"
#include "svc/disc/prefetch_wires.h"
#include "svc/io_pass.h"
#include "svc/mount_refusal.h"
#include "svc/save_stage_crossings.h"
#include "svc/storage_service.h"

namespace mister::fw {

struct DiscWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit DiscWires(Ground& ground) noexcept;
    DiscWires(const DiscWires&) = delete;
    DiscWires& operator=(const DiscWires&) = delete;

    svc::disc::PrefetchWires prefetch_;
    svc::IoPassCell io_pass_{};
    svc::SaveStageOrders save_stage_orders_;
    svc::SaveStageCell save_stage_cell_{};
    cores::RemountCell remount_cell_{};
    cores::MountReadsCell mount_reads_cell_{};
    svc::MountRefusalCell mount_refusal_cell_{};

    proto::SlotDoors slot_doors_;

    svc::StorageService storage_;
};

}
