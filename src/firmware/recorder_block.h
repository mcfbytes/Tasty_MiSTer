// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "app/capture/avi_encoder.h"
#include "app/capture/avi_write_status.h"
#include "app/capture/avi_writer.h"
#include "app/capture/capture_main.h"
#include "app/capture/chunk_slot.h"
#include "app/capture/encode_main.h"
#include "app/capture/encode_status.h"
#include "app/capture/frame_copier.h"
#include "app/capture/frame_hasher.h"
#include "app/capture/raw_frame_slot.h"
#include "app/capture/rec_control.h"
#include "app/capture/rec_write_main.h"
#include "app/capture/rec_write_status.h"
#include "app/recorder_control.h"
#include "app/capture/recorder_status.h"
#include "app/replay_status.h"
#include "boot_parts.h"
#include "device_block.h"
#include "hal/scaler_buffers.h"
#include "recorder_wires.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/polled.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "main_cx.h"
#include "os/nanosleep_delay.h"
#include "os/thread_cpu_clock.h"

namespace mister::fw {

class RecorderBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    RecorderBlock(
        const BootParts& plat,
        const DeviceBlock::Parts& parts,
        RecorderWires& wires,
        OpenVerdict& verdict,
        const app::ReplayStatusCell& replay_status
    );
    RecorderBlock(const RecorderBlock&) = delete;
    RecorderBlock& operator=(const RecorderBlock&) = delete;

    [[nodiscard]] std::optional<app::capture::CaptureMain> make_capture_main(
        const MainCx&
    ) noexcept;
    [[nodiscard]] std::optional<app::capture::EncodeMain> make_encode_main(const MainCx&) noexcept;
    [[nodiscard]] std::optional<app::capture::RecWriteMain> make_rec_write_main(
        const MainCx&
    ) noexcept;

    [[nodiscard]] app::capture::RecorderStatusCell& status() noexcept { return wires_.rec_status_; }

    [[nodiscard]] app::capture::EncodeStatusCell& encode_status() noexcept {
        return wires_.encode_status_;
    }

    [[nodiscard]] app::capture::RecWriteStatusCell& rec_write_status() noexcept {
        return wires_.rec_write_status_;
    }

    [[nodiscard]] app::capture::AviWriteStatusCell& avi_write_status() noexcept {
        return wires_.avi_write_status_;
    }

private:
    [[nodiscard]] static std::optional<hal::ScalerBuffers> map_scaler_buffers(
        const BootParts& plat,
        OpenVerdict& verdict
    );

public:
    RecorderWires& wires_;
    os::ThreadCpuClock encode_cpu_{};
    os::NanosleepDelay encode_delay_{};
    os::NanosleepDelay capture_delay_{};
    app::capture::FrameCopier copier_;
    app::capture::AviEncoder avi_encoder_;
    app::capture::FrameHasher hasher_;
    app::capture::SidecarWriter sidecar_writer_;
    app::capture::AviWriter avi_writer_;
    std::optional<xthread::SeatParkFds<SeatTag::Capture>> capture_fds_;
    std::optional<xthread::SeatParkFds<SeatTag::Encode>> encode_fds_;
    std::optional<xthread::SeatParkFds<SeatTag::RecWrite>> rec_write_fds_;
    app::RecorderControl recorder_;
};

}
