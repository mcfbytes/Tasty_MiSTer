// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/output_size.h"
#include "infra/seat.h"
#include "svc/resolution.h"
#include "svc/types.h"
#include "svc/video/modeline.h"
#include "svc/video/scaler_slot_mode.h"
#include "svc/video/scaling_policy.h"
#include "svc/video/shadow_mask.h"
#include "svc/video/vscale_border.h"
#include "svc/video/yc_pars.h"

namespace mister::app {

class ScalingDesk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class CapsMove : std::uint8_t { None, Features, Downscale };

    void on_load_edge() noexcept { per_load_ = PerLoad{}; }

    void on_apply(const svc::video::Modeline& programmed) noexcept;
    [[nodiscard]] OutputSize output_size() const noexcept;
    [[nodiscard]] svc::video::OutputLines output_lines() const noexcept;

    [[nodiscard]] svc::Resolution named_size() const noexcept;

    void set_vscale(svc::VscaleMode mode, svc::video::VscaleBorder border) noexcept;

    [[nodiscard]] svc::VscaleMode vscale_mode() const noexcept { return vscale_mode_; }

    void set_filter_mode(svc::video::ScalerSlotMode mode) noexcept { per_load_.filter_mode = mode; }

    [[nodiscard]] svc::video::ScalerSlotMode filter_mode() const noexcept {
        return per_load_.filter_mode;
    }

    [[nodiscard]] CapsMove take_caps(std::optional<svc::ScalerCaps> answered);

    void note_overflow(svc::Resolution picture);

    [[nodiscard]] bool compose_yc(
        const svc::video::VideoSample& s,
        svc::video::YcOutput out,
        svc::video::NtscMode mode
    ) noexcept;

    [[nodiscard]] svc::video::ScalingPolicy policy(bool front_end) const noexcept;

private:
    struct PerLoad {
        svc::video::ScalerSlotMode filter_mode{};
        svc::ScalerCaps caps{};
        svc::Resolution overflow_seen{};
    };

    std::uint16_t scrw_ = 0;
    std::uint16_t scrh_ = 0;
    bool pixel_repeat_ = false;
    svc::VscaleMode vscale_mode_ = svc::VscaleMode::Fit;
    svc::video::VscaleBorder vscale_border_{};
    svc::video::YcPars yc_{};
    PerLoad per_load_{};
};

}
