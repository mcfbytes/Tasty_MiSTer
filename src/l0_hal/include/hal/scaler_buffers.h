// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/aperture_node_decl.h"
#include "hal/aperture_region.h"
#include "hal/aperture_span.h"
#include "hal/fpga_aperture.h"
#include "hal/fpga_memory.h"
#include "hal/node_region.h"
#include "hal/region_decl.h"
#include "hal/phys_region.h"
#include "hal/scaler_header.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::hal {

class ScalerBuffers {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kBuffers = 3;

    static constexpr std::size_t kStrideLarge = 0x0080'0000u;
    static constexpr std::size_t kStrideSmall = 0x0020'0000u;
    static constexpr std::size_t kSpanBytes = kBuffers * kStrideLarge;

    [[nodiscard]] static constexpr Ex<ApertureRegion> span_of(
        const FpgaAperture& aperture,
        const ApertureRegion& scaler_out
    ) {
        return aperture.resolve(scaler_out.region().phys, kSpanBytes, "scaler-triple");
    }

    [[nodiscard]] static Ex<ScalerBuffers> map(
        const FpgaAperture& aperture,
        const ApertureNodeDecl& node,
        const ApertureRegion& scaler_out
    );

    [[nodiscard]] static Ex<ScalerBuffers> map(const NodeRegion& scaler_out);

    [[nodiscard]] static std::optional<Ex<ScalerBuffers>> of_board(
        std::span<const RegionDecl> regions,
        const FpgaAperture& aperture,
        const ApertureNodeDecl& node
    );

    ScalerBuffers(ScalerBuffers&&) noexcept = default;
    ScalerBuffers& operator=(ScalerBuffers&&) noexcept = default;
    ScalerBuffers(const ScalerBuffers&) = delete;
    ScalerBuffers& operator=(const ScalerBuffers&) = delete;
    ~ScalerBuffers() = default;

    [[nodiscard]] Ex<ScalerHeader> header(std::size_t off) const;

    [[nodiscard]] Ex<void> copy(std::size_t off, std::span<std::byte> dst) const;

    [[nodiscard]] std::size_t len() const noexcept { return mem_.region().len; }

    [[nodiscard]] bool uio_bound() const noexcept { return mem_.uio_bound(); }

private:
    friend struct ScalerBuffersTestAccess;

    explicit ScalerBuffers(FpgaMemory m) noexcept : mem_(std::move(m)) {}

    FpgaMemory mem_;
};

void copy_wide(std::span<std::byte> dst, ApertureSpan src) noexcept;
void copy_wide(ApertureSpan dst, std::span<const std::byte> src) noexcept;

}
