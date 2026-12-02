// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/fact.h"
#include "hal/output_decl.h"
#include "hal/scanout_decl.h"
#include "hal/transmitter_reach.h"

namespace mister::hal {

struct VideoOutDecl {
    Fact<TransmitterReach> transmitter;
    const char* fb_device;
    const char* vsync_device;
    ScanoutDecl scanout;
    OutputDecl output;
};

}
