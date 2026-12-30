// SPDX-License-Identifier: GPL-3.0-or-later
#include "recorder_block.h"

#include <utility>

#include "open_verdict.h"

#include "hal/board_regions.h"
#include "infra/prelude.h"

namespace mister::fw {

std::optional<hal::ScalerBuffers> RecorderBlock::map_scaler_buffers(
    const BootParts& plat,
    OpenVerdict& verdict
) {
    std::optional<hal::ScalerBuffers> out;
    auto m = hal::ScalerBuffers::of_board(plat.regions, plat.fpga_mem, plat.aperture_node);
    if (!m)
        return out;
    if (*m) {
        out.emplace(std::move(**m));
    } else {
        verdict.refuse("T-CAPTURE: ScalerBuffers::map", m->error());
    }
    return out;
}

RecorderBlock::RecorderBlock(
    const BootParts& plat,
    const DeviceBlock::Parts& parts,
    RecorderWires& wires,
    OpenVerdict& verdict,
    const app::ReplayStatusCell& replay_status
)
    : wires_(wires),
      copier_{
          app::capture::FrameCopier::Wiring{
              .clock = parts.wires.clock,
              .delay = capture_delay_,
              .control = wires_.rec_control_,
              .status = wires_.rec_status_,
              .demand = parts.cells.frame_demand,
              .frames = parts.cells.core_frames,
              .replay = replay_status,
              .writer = wires_.rec_write_status_,
              .avi_writer = wires_.avi_write_status_,
              .video = parts.cells.video.geometry,
              .channel = wires_.raw_frames_,
              .slab = wires_.raw_slab_
          },
          map_scaler_buffers(plat, verdict)
      },
      avi_encoder_{app::capture::AviEncoder::Wiring{
          .out = infra::OptRef<app::capture::ChunkChannel>{wires_.chunks_},
          .slab = infra::OptRef<app::capture::ChunkSlab>{wires_.chunk_slab_},
          .raw = infra::OptRef<const app::capture::RawFrameChannel>{wires_.raw_frames_},
          .clock = infra::OptRef<const os::IClock>{parts.wires.clock},
          .cpu = infra::OptRef<const os::IClock>{encode_cpu_}
      }},
      hasher_{app::capture::FrameHasher::Wiring{
          .channel = wires_.raw_frames_,
          .slab = wires_.raw_slab_,
          .out = wires_.sidecar_ring_,
          .status = wires_.encode_status_,
          .clock = parts.wires.clock,
          .video = avi_encoder_
      }},
      sidecar_writer_{app::capture::SidecarWriter::Wiring{.status = wires_.rec_write_status_}},
      avi_writer_{app::capture::AviWriter::Wiring{
          .in = wires_.chunks_,
          .slab = wires_.chunk_slab_,
          .status = wires_.avi_write_status_
      }},
      recorder_{app::RecorderControl::Wiring{
          .control = infra::OptRef<app::capture::RecControlChannel>{wires_.rec_control_},
          .status = infra::OptRef<const app::capture::RecorderStatusCell>{wires_.rec_status_},
          .writer = infra::OptRef<const app::capture::RecWriteStatusCell>{wires_.rec_write_status_},
          .diag = infra::OptRef<xthread::DiagLog>{parts.wires.diag},
          .identity = infra::OptRef<const app::IdentityLatch>{parts.cells.link.identity}
      }} {

    auto c = parts.ground.stops.open(parts.ground.wakes.capture_wake);
    if (!c) {
        verdict.refuse("T-CAPTURE: ParkFds::create", c.error());
        return;
    }
    auto e = parts.ground.stops.open(parts.ground.wakes.encode_wake);
    if (!e) {
        verdict.refuse("T-ENCODE: ParkFds::create", e.error());
        return;
    }
    auto w = parts.ground.stops.open(parts.ground.wakes.rec_write_wake);
    if (!w) {
        verdict.refuse("T-RECWRITE: ParkFds::create", w.error());
        return;
    }
    capture_fds_.emplace(std::move(*c));
    encode_fds_.emplace(std::move(*e));
    rec_write_fds_.emplace(std::move(*w));
}

std::optional<app::capture::CaptureMain> RecorderBlock::make_capture_main(const MainCx&) noexcept {
    if (!capture_fds_)
        return std::nullopt;
    return std::optional<app::capture::CaptureMain>{
        std::in_place,
        copier_,
        std::move(*capture_fds_)
    };
}

std::optional<app::capture::EncodeMain> RecorderBlock::make_encode_main(const MainCx&) noexcept {
    if (!encode_fds_)
        return std::nullopt;
    return std::optional<app::capture::EncodeMain>{
        std::in_place,
        hasher_,
        std::move(*encode_fds_),
        encode_delay_
    };
}

std::optional<app::capture::RecWriteMain> RecorderBlock::make_rec_write_main(
    const MainCx&
) noexcept {
    if (!rec_write_fds_)
        return std::nullopt;
    return std::optional<app::capture::RecWriteMain>{
        std::in_place,
        sidecar_writer_,
        avi_writer_,
        wires_.sidecar_ring_,
        std::move(*rec_write_fds_)
    };
}

}
