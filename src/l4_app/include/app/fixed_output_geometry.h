// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <utility>

#include "app/output_geometry.h"
#include "app/output_size.h"
#include "hal/fact_field.h"
#include "hal/output_decl.h"
#include "infra/error.h"
#include "infra/seat.h"

namespace mister::app {

class FixedOutputGeometry final : public IOutputGeometry {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit FixedOutputGeometry(OutputSize size) noexcept : size_(size) {}

    [[nodiscard]] static std::optional<FixedOutputGeometry> of(
        const hal::OutputDecl& decl
    ) noexcept {
        const auto mode = decl.fixed_mode();
        if (!mode)
            return std::nullopt;
        const auto m = mode->resolve(ERR_SITE(), hal::fact_ordinal(hal::FactField::VideoOutput));
        if (!m)
            return std::optional<FixedOutputGeometry>{std::in_place, OutputSize{}};
        return std::optional<FixedOutputGeometry>{
            std::in_place,
            OutputSize::of_screen(m->width, m->height)
        };
    }

    [[nodiscard]] OutputSize output_size() const noexcept override {
        TASTY_SEAT_BODY(FixedOutputGeometry);
        return size_;
    }

private:
    OutputSize size_;
};

[[nodiscard]] inline const IOutputGeometry& output_geometry(
    const std::optional<FixedOutputGeometry>& fixed,
    const IOutputGeometry& negotiated
) noexcept {
    if (fixed)
        return *fixed;
    return negotiated;
}

}
