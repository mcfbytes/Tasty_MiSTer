// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/capture/scaler_frame_source.h"
#include "app/screenshot_queue.h"
#include "app/video_geometry_record.h"
#include "boot_parts.h"
#include "capture_wires.h"
#include "hal/fpga_memory.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "open_verdict.h"

namespace mister::fw {

class CaptureBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        app::ScreenshotQueue& shots;
        infra::OptRef<app::capture::IFrameSource> source{};
    };

    CaptureBlock(
        const BootParts& plat,
        const app::VideoGeometryCell& geometry,
        CaptureWires& wires,
        OpenVerdict& verdict
    ) noexcept;
    CaptureBlock(const CaptureBlock&) = delete;
    CaptureBlock& operator=(const CaptureBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept;

private:
    [[nodiscard]] std::optional<app::capture::ScalerFrameSource> open_source_(
        const BootParts& plat,
        const app::VideoGeometryCell& geometry,
        OpenVerdict& verdict
    ) noexcept;
    [[nodiscard]] static std::optional<Ex<hal::FpgaMemory>> map_scaler_out_(
        const BootParts& plat
    ) noexcept;

    CaptureWires& wires_;
    std::optional<app::capture::ScalerFrameSource> frame_src_;
};

}
