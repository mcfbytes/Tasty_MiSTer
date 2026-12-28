// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "cores/core_folders.h"
#include "hal/fpga_aperture.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/status_cell.h"
#include "svc/vfs.h"

namespace mister::cores {

class ILoader;
struct CoreProfile;
struct LoaderMemo;

struct LoaderContext {
    TASTY_SEAT_EXEMPT(const_shared);
    const svc::Vfs& vfs;
    const CoreProfile& profile;
    bool turbo = false;
    LoaderMemo& memo;

    hal::FpgaAperture aperture{};

    infra::OptRef<const proto::StatusCell> status_cell{};

    CoreFolders folders{};
};

using MakeLoader = std::unique_ptr<ILoader> (*)(const LoaderContext&);

}
