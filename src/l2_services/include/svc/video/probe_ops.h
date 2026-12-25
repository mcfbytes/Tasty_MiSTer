// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link/link.h"
#include "svc/video/geometry_gate.h"
#include "svc/video/picture_place.h"
#include "svc/video/shadow_mask_word.h"
#include "svc/video/video_sample.h"
#include "svc/video/video_wire_emit.h"
#include "svc/video/yc_pars.h"

namespace mister::svc::video {

class IFilterResend;
struct ScalerSlotMode;

struct GeometryPass {
    VideoSample sample{};
    bool res_changed = false;
    bool fb_changed = false;
    bool changed = false;
    bool resent = false;
    bool yc_sent = false;
};

struct GeometryResult {
    GeometryPass pass{};
    GeometryGate gate{};
};

class ProbeOps final {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit ProbeOps(proto::link::Link& link) noexcept : link_(link) {}

    ProbeOps(const ProbeOps&) = delete;
    ProbeOps& operator=(const ProbeOps&) = delete;

    [[nodiscard]] Ex<hal::LinkWord> emit_filter_mode(ScalerSlotMode mode);

    [[nodiscard]] Ex<hal::LinkWord> emit_shadow_mask(ShadowMaskWord flag);

    [[nodiscard]] Ex<hal::LinkWord> emit_hdmi_int_probe();

    [[nodiscard]] Ex<hal::LinkWord> emit_gamma_probe();

    [[nodiscard]] Ex<hal::LinkWord> emit_afilter_probe();

    [[nodiscard]] Ex<void> emit_table_chunk(TableOp op, std::span<const hal::LinkWord> words);

    [[nodiscard]] Ex<PlaceReport> read_place_report();

    [[nodiscard]] Ex<GeometryResult> sample_video_geometry(
        bool force,
        const GeometryGate& gate,
        IFilterResend& filters
    );

private:
    struct VresStep {
        ResWord res{};
        bool res_changed = false;
        bool vi_seen = false;
        VideoSample sample{};
    };

    struct FbParStep {
        FbParCrc crc{};
        bool fb_changed = false;
        VideoSample sample{};
    };

    struct VfilterStep {
        FltFlags flags{};
        bool tail_deferred = false;
        bool resent = false;
        VideoSample sample{};
    };

    [[nodiscard]] Ex<VresStep> read_vres_(const GeometryGate& gate, bool force);
    [[nodiscard]] Ex<FbParStep> read_fb_par_(
        const GeometryGate& gate,
        bool force,
        bool res_changed,
        const VideoSample& base
    );
    [[nodiscard]] Ex<bool> send_yc_(bool needed, const YcPars& yc);
    [[nodiscard]] Ex<VfilterStep> send_vfilter_(
        const GeometryGate& gate,
        bool resend,
        IFilterResend& filters,
        const VideoSample& base
    );
    [[nodiscard]] Ex<void> send_scaling_(const ScalingPolicy& policy, const VideoSample& sample);

    proto::link::Link& link_;
};

}
