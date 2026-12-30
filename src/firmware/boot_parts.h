// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "app/cmd_fifo.h"
#include "api_paths.h"
#include "connect_paths.h"
#include "hal/aperture_node_decl.h"
#include "hal/boot_handoff.h"
#include "hal/bridge_sequencer.h"
#include "hal/doorbell_policy.h"
#include "hal/ocram_node.h"
#include "hal/fpga_aperture.h"
#include "hal/fpga_programmer.h"
#include "hal/kernel_contract.h"
#include "infra/opt_ref.h"
#include "hal/board_link.h"
#include "hal/link_timing.h"
#include "hal/ocram_platform.h"
#include "hal/link_lender.h"
#include "hal/memory_model.h"
#include "hal/region_decl.h"
#include "hal/pixel_clock_reach.h"
#include "hal/scanout_ask.h"
#include "hal/phys_region.h"
#include "hal/pixel_pll.h"
#include "hal/rate_method.h"
#include "hal/program_geometry.h"
#include "hal/thread_map.h"
#include "hal/video_out_decl.h"
#include "app/log_lane.h"
#include "app/lw_reach.h"
#include "infra/xthread/rt_stats.h"
#include "infra/xthread/wake_flag.h"
#include "infra/prelude.h"
#include "os/kernel_rt.h"
#include "os/types.h"
#include "os/uio_line_space.h"
#include "reactor/executive.h"
#include "reactor/round_timer.h"
#include "svc/input/input_enumerator.h"
#include "svc/vfs.h"
#include "infra/error.h"

namespace mister::hal {
class DiskLamp;
}

namespace mister::fw {

struct RtEvidence;

inline constexpr const char* kDiagPath = "/tmp/MiSTer_diag";

struct BootParts {
    hal::IBoardLink& link;
    hal::IBridgeSequencer& bridges;
    hal::IFpgaProgrammer& programmer;

    infra::OptRef<hal::IBootHandoff> boot_page{};
    hal::FpgaAperture fpga_mem;
    hal::PhysRegion lw_window;

    hal::OcramNode ocram_window{};

    infra::OptRef<hal::IOcramPlatform> ocram_platform{};

    infra::OptRef<hal::ILinkLender> link_lender{};

    infra::OptRef<app::ILwReach> lw_reach{};

    infra::OptRef<hal::ScanoutAskCell> scanout_ask{};

    infra::OptRef<const hal::PixelClockReachCell> pixel_clock_reach{};

    infra::OptRef<const hal::RateFactsCell> rate_facts{};

    std::span<const hal::RegionDecl> regions;
    hal::DoorbellPolicy doorbells;
    os::UioLineSpace doorbell_nodes;
    hal::ApertureNodeDecl aperture_node{};
    hal::VideoOutDecl video;
    const hal::IPixelPll& pixel_pll;
    hal::KernelContract kernel;

    infra::OptRef<hal::DiskLamp> disk_lamp{};
    const hal::ThreadMap& threads;
    reactor::Executive& exec;

    xthread::WakeFlag& rt_wake;
    xthread::RtStats& stats;

    reactor::RoundTimer& round_timer;
    app::LogLane& rt_lane;
    const svc::Vfs& vfs;

    std::string_view input_dir = svc::input::kDefaultInputDir;

    RtEvidence& rt_evidence;

    os::KernelRt kernel_rt = os::KernelRt::Unknown;

    std::string_view board_model{};

    bool storage_sd_fallback = false;

    std::optional<hal::LinkTimingValues> link_timing;
    hal::ChunkBytes program_chunk;
    hal::LinkStanding link_standing = hal::LinkStanding::StandsBy;

    const char* cmd_fifo_path = app::kCmdFifoPath;
    const char* diag_path = kDiagPath;

    ConnectPaths connect{};

    ApiPaths api{};
};

}
