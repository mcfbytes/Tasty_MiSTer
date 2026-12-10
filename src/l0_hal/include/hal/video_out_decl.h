// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/fact.h"
#include "hal/fact_field.h"
#include "hal/output_decl.h"
#include "hal/scaler_decl.h"
#include "hal/scanout_decl.h"
#include "hal/transmitter_reach.h"

namespace mister::hal {

struct VideoOutDecl {
    Fact<TransmitterReach> transmitter;
    const char* fb_device;
    const char* vsync_device;
    ScanoutDecl scanout;
    OutputDecl output;
    ScalerDecl scaler{};
};

[[nodiscard]] inline bool sends_scaler_filters(const VideoOutDecl& video) noexcept {
    if (video.output.kind() == OutputKind::Negotiated)
        return true;
    const Ex<ScalerFilters> filters = video.scaler.filters.resolve(
        ERR_SITE(),
        fact_ordinal(FactField::VideoScaler)
    );
    return filters && *filters == ScalerFilters::Taken;
}

}
