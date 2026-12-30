// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "hal/pixel_pll.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/uio_opcodes.h"
#include "svc/video/filter_kernel.h"
#include "svc/video/geometry_mirror.h"
#include "svc/video/hdmi_link.h"
#include "svc/video/modeline.h"
#include "svc/video/modeline_item.h"
#include "svc/video/parsed_mode.h"
#include "svc/video/pll_block.h"
#include "svc/types.h"
#include "svc/video/video_sample.h"
#include "svc/video/video_timing.h"
#include "svc/video/video_wire_emit.h"

namespace mister::svc::video {

class VideoService {
    TASTY_SEAT_RESIDENT(Ui);

public:
    class IVideoWireSink;
    class IResolutionSampler;

    VideoService() noexcept = default;
    VideoService(const VideoService&) = delete;
    VideoService& operator=(const VideoService&) = delete;

    [[nodiscard]] Ex<video_timing::ParsedMode> parse_mode(std::string_view spec) const;

    [[nodiscard]] Ex<void> apply(
        IVideoWireSink& sink,
        const hal::IPixelPll& pll,
        const Modeline& m,
        PllBlock block,
        Modeline::WireOptions opt
    );

    [[nodiscard]] Ex<void> poll_resolution(IResolutionSampler& sampler);

    HdmiLink& hdmi() noexcept { return hdmi_; }

    const HdmiLink& hdmi() const noexcept { return hdmi_; }

    class IVideoWireSink {
    public:
        virtual ~IVideoWireSink() = default;
        [[nodiscard]] virtual Ex<void> publish(
            proto::UioOp opcode,
            std::span<const hal::LinkWord> words
        ) = 0;

    protected:
        IVideoWireSink() = default;
        IVideoWireSink(const IVideoWireSink&) = default;
        IVideoWireSink& operator=(const IVideoWireSink&) = default;
    };

    class IResolutionSampler {
    public:
        virtual ~IResolutionSampler() = default;
        [[nodiscard]] virtual Ex<VideoSample> sample() = 0;
        virtual void request_force() noexcept = 0;

    protected:
        IResolutionSampler() = default;
        IResolutionSampler(const IResolutionSampler&) = default;
        IResolutionSampler& operator=(const IResolutionSampler&) = default;
    };

    void set_supports_pr(bool v) noexcept { supports_pr_ = v; }

    bool supports_pr() const noexcept { return supports_pr_; }

    const VideoSample& info() const noexcept { return mirror_.last; }

    Generation resolution_generation() const noexcept { return res_gen_; }

    void reset_resolution_gate(IResolutionSampler& sampler) noexcept {
        mirror_ = GeometryMirror{};
        sampler.request_force();
    }

private:
    HdmiLink hdmi_{};

    GeometryMirror mirror_{};
    Generation res_gen_{};
    bool supports_pr_ = true;
};

}
