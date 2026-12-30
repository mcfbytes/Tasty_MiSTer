// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "cores/disk_port.h"
#include "cores/save_copy_level.h"
#include "cores/mount_reads.h"
#include "cores/remount_asked.h"
#include "hal/aperture_node_decl.h"
#include "hal/doorbell_policy.h"
#include "hal/fpga_aperture.h"
#include "hal/irq_pin.h"
#include "hal/phys_region.h"
#include "hal/reg_port.h"
#include "hal/sys_directory.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"
#include "infra/seat.h"
#include "os/types.h"
#include "os/uio_line_space.h"
#include "svc/mount_refusal.h"

namespace mister::svc {
class SaveStageKeeper;
class Vfs;
}

namespace mister::svc::disc {
class DiscReadService;
}

namespace mister::os {
class IClock;
}

namespace mister::proto {
class IImageSink;
}

namespace mister::cores {
class IMailboxPort;
}

namespace mister::app {

namespace pcm {
class PcmRingFeeder;
}

struct CoreTerms {
    TASTY_SEAT_EXEMPT(const_shared);
    const os::IClock& clock;
    proto::IImageSink& bulk;

    svc::disc::DiscReadService& discs;
    cores::IMailboxPort& mailbox;
    pcm::PcmRingFeeder& feeder;
    infra::OptRef<const svc::Vfs> vfs{};
    cores::DiskPorts disk{};

    infra::OptRef<xthread::WakeFlag> disk_activity{};

    infra::OptRef<cores::RemountCell> remount{};
    infra::OptRef<cores::MountReadsCell> mount_reads{};
    infra::OptRef<svc::MountRefusalCell> mount_refusals{};

    infra::OptRef<svc::SaveStageKeeper> save_keeper{};
    infra::OptRef<const cores::SaveCopyCell> save_copy{};
    hal::FpgaAperture aperture{};
    hal::ApertureNodeDecl aperture_node{};

    hal::DoorbellPolicy doorbells{};
    hal::PhysRegion lw_window{};
    std::span<std::uint32_t> lw_image{};

    infra::OptRef<hal::IRegPort<hal::SysDirectory>> lw_header{};
    os::UioLineSpace doorbell_nodes{};
    os::CpuMask doorbell_cpus{};
    const char* proc_root = hal::kProcRoot;
};

}
