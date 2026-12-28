// SPDX-License-Identifier: GPL-3.0-or-later
#include "hd_osd_block.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>

#include "app/hd/front_end_logo.h"
#include "app/hd/hd_look_ini.h"
#include "hal/fpga_memory.h"
#include "hal/board_regions.h"
#include "hal/scaler_buffers.h"
#include "proto/osd_rotation.h"
#include "proto/rotation_dir.h"
#include "infra/xthread/park_fds.h"
#include "infra/prelude.h"
#include "app/hd/slint_raster.h"

namespace mister::fw {

namespace {

constexpr app::hd::LogoRotation logo_rotation_of(proto::OsdRotation r) noexcept {
    switch (r) {
        case proto::OsdRotation::Right:
            return app::hd::LogoRotation::Left;
        case proto::OsdRotation::Left:
            return app::hd::LogoRotation::Right;
        case proto::OsdRotation::None:
            break;
    }
    return app::hd::LogoRotation::Upright;
}

constexpr app::hd::LogoRotation logo_rotation_of(proto::OsdRotate r) noexcept {
    return logo_rotation_of(proto::osd_rotations_for(r, proto::RotationDir::None).hdmi);
}

static_assert(logo_rotation_of(proto::OsdRotate::None) == app::hd::LogoRotation::Upright);
static_assert(logo_rotation_of(proto::OsdRotate::Right) == app::hd::LogoRotation::Left);
static_assert(logo_rotation_of(proto::OsdRotate::Left) == app::hd::LogoRotation::Right);
static_assert(logo_rotation_of(proto::OsdRotate::MatchGame) == app::hd::LogoRotation::Upright);

}

app::hd::HdRenderKnobs hd_render_knobs_of(const svc::ConfigSnapshot& c) noexcept {
    const app::hd::LogoRotation rotation = logo_rotation_of(c.osd_rotate());
    return app::hd::HdRenderKnobs{
        .rate = app::hd::HdFrameRate::per_second(c.hd_osd_fps_ini()),
        .logo =
            app::hd::FrontEndLogoKnobs{
                .show = c.logo(),
                .rotation = rotation,
                .direct_video = svc::direct_video_resolved(c) != svc::DirectVideo::Off
            },
        .reading = app::hd::HdReading{
            .text = app::hd::text_size_of_ini(c.hd_text_size()),
            .contrast = app::hd::contrast_of_ini(c.hd_high_contrast()),
            .panel = app::hd::panel_fill_of_ini(c.hd_reduce_transparency())
        }
    };
}

std::optional<app::hd::HdRenderer::Frame> HdOsdBlock::map_frame_(
    const BootParts& plat,
    OpenVerdict& verdict
) noexcept {
    app::hd::HdRasters rasters = app::hd::make_hd_rasters();
    if (!std::ranges::all_of(rasters, [](const auto& r) { return r != nullptr; })) {
        return std::nullopt;
    }
    const auto region = hal::BoardRegions::aperture_region(plat.regions, hal::RegionId::VideoFb);
    if (!region)
        return std::nullopt;
    auto mem = hal::FpgaMemory::map_scanout(plat.aperture_node, *region, plat.video.fb_device);
    if (!mem) {
        verdict.refuse("T-HDOSD: FpgaMemory::map(video-fb)", mem.error());
        return std::nullopt;
    }
    std::fprintf(
        stderr,
        "mister: T-HDOSD slots mapped via %s\n",
        hal::mapping_name(mem->mapping())
    );
    hd_raster_ = true;
    return app::hd::HdRenderer::Frame{wires_.hd_flips_, std::move(*mem), std::move(rasters)};
}

HdOsdBlock::HdOsdBlock(
    const BootParts& plat,
    const os::IClock& clock,
    app::HpsFramebuffer& fb,
    const app::IOutputGeometry& output,
    const app::VideoStatsCell& stats,
    HdOsdBlockWires& wires,
    xthread::WakeRef<SeatTag::HdOsd> hd_wake,
    SeatStops& stops,
    OpenVerdict& verdict
)
    : wires_(wires),
      hd_renderer_{
          app::hd::HdRenderer::Wiring{
              .clock = clock,
              .ask = wires_.hd_ask_,
              .status = wires_.hd_status_,
              .vfs = infra::OptRef<const svc::Vfs>{plat.vfs}
          },
          map_frame_(plat, verdict)
      },
      hd_screen_{app::hd::HdOsdScreen::Wiring{
          .ask = wires_.hd_ask_,
          .status = wires_.hd_status_,
          .flips = wires_.hd_flips_,
          .wake = hd_wake,
          .fb = fb,
          .output = output,
          .stats = stats,
          .clock = clock,
          .vt = infra::OptRef<os::IVtMode>{hd_vt_console_},
          .cursor = plat.video.scanout.block() ? app::hd::ConsoleCursor::KeptHidden
                                               : app::hd::ConsoleCursor::Restored
      }} {

    if (!hd_raster_)
        return;
    if (auto fds = stops.open(hd_wake)) {
        hd_fds_.emplace(std::move(*fds));
    } else {
        verdict.refuse("T-HDOSD: ParkFds::create", fds.error());
    }
    if (auto sc = hal::ScalerBuffers::of_board(plat.regions, plat.fpga_mem, plat.aperture_node)) {
        if (*sc) {
            hd_renderer_.bind_scaler(std::move(**sc));
        } else {
            verdict.refuse("T-HDOSD: ScalerBuffers::map", sc->error());
        }
    }
}

void HdOsdBlock::latch(const svc::ConfigSnapshot& c) noexcept {
    if (!hd_raster_)
        return;
    hd_renderer_.set_knobs(hd_render_knobs_of(c));
    hd_renderer_.set_look(app::hd::hd_look_from_ini(c));
}

std::optional<app::hd::HdOsdMain> HdOsdBlock::make_main(const MainCx&) noexcept {
    if (!hd_raster_ || !hd_fds_)
        return std::nullopt;
    return std::optional<app::hd::HdOsdMain>{
        std::in_place,
        hd_renderer_,
        std::move(seated(hd_fds_, "T-HDOSD bound past a refused open"))
    };
}

infra::OptRef<app::hd::HdOsdScreen> HdOsdBlock::screen() noexcept {
    if (!hd_raster_ || !hd_fds_)
        return infra::OptRef<app::hd::HdOsdScreen>{};
    return infra::OptRef<app::hd::HdOsdScreen>{hd_screen_};
}

}
