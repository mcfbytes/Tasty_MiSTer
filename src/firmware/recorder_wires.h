// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/capture/avi_write_status.h"
#include "app/capture/chunk_slot.h"
#include "app/capture/encode_status.h"
#include "app/capture/raw_frame_slot.h"
#include "app/capture/rec_control.h"
#include "app/capture/rec_write_status.h"
#include "app/capture/recorder_status.h"
#include "app/capture/sidecar_msg.h"
#include "ground.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/polled.h"
#include "os/nanosleep_delay.h"
#include "os/thread_cpu_clock.h"

namespace mister::fw {

struct RecorderWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit RecorderWires(Ground& ground) noexcept;
    RecorderWires(const RecorderWires&) = delete;
    RecorderWires& operator=(const RecorderWires&) = delete;

    os::ThreadCpuClock encode_cpu_{};
    os::NanosleepDelay delay_{};
    app::capture::RecControlChannel rec_control_;
    app::capture::RecorderStatusCell rec_status_{};
    app::capture::EncodeStatusCell encode_status_{};
    app::capture::RecWriteStatusCell rec_write_status_{};
    app::capture::RawFrameChannel raw_frames_;
    app::capture::RawFrameSlab raw_slab_{};
    app::capture::SidecarRing sidecar_ring_;
    app::capture::AviWriteStatusCell avi_write_status_{};
    app::capture::ChunkChannel chunks_;
    app::capture::ChunkSlab chunk_slab_{};
};

}
