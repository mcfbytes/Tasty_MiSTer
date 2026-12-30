// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/image_tools.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/kernel_release.h"
#include "os/kernel_rt.h"

namespace mister::fw {

struct BootParts;

struct BootFacts {
    TASTY_SEAT_EXEMPT(component);
    FixedStr<16, StrFit::Clip> version{};
    FixedStr<8, StrFit::Clip> os_version{};
    os::KernelRt kernel = os::KernelRt::Unknown;
    os::KernelRelease kernel_release{};
    FixedStr<24, StrFit::Clip> board{};
    bool storage_usb = false;
    bool storage_sd_fallback = false;
    app::ImageTools tools{};
};

[[nodiscard]] BootFacts read_boot_facts(const BootParts& plat) noexcept;

}
