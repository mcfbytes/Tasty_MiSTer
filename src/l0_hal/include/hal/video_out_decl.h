// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/fact.h"
#include "hal/fact_field.h"
#include "hal/output_decl.h"
#include "hal/scaler_decl.h"
#include "hal/scanout_decl.h"
#include "hal/transmitter_reach.h"
#include "infra/error.h"
#include "infra/prelude.h"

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

[[nodiscard]] inline Ex<std::optional<I2cBusRange>> transmitter_buses(
    const VideoOutDecl& video,
    infra::ErrorSite site
) noexcept {
    const Ex<TransmitterReach> reach = video.transmitter.resolve(
        site,
        fact_ordinal(FactField::VideoTransmitter)
    );
    if (!reach)
        return std::unexpected(reach.error());
    return reach->buses();
}

[[nodiscard]] inline bool fabric_programs_transmitter(const VideoOutDecl& video) noexcept {
    const Ex<std::optional<I2cBusRange>> buses = transmitter_buses(video, ERR_SITE());
    return buses && !buses->has_value();
}

}
