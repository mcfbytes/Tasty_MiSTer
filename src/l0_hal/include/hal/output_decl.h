// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/fact.h"
#include "infra/opt_ref.h"
#include "os/screen_types.h"

namespace mister::hal {

enum class OutputKind : std::uint8_t { Negotiated, Fixed };

struct RefreshHz {
    std::uint32_t v = 0;
    friend constexpr bool operator==(RefreshHz, RefreshHz) = default;
};

struct OutputMode {
    os::ScreenColumns width{};
    os::ScreenLines height{};
    RefreshHz refresh{};
    friend constexpr bool operator==(const OutputMode&, const OutputMode&) = default;
};

class OutputDecl {
public:
    [[nodiscard]] static constexpr OutputDecl negotiated() noexcept { return OutputDecl{}; }

    [[nodiscard]] static constexpr OutputDecl fixed(Fact<OutputMode> mode) noexcept {
        return OutputDecl{mode};
    }

    [[nodiscard]] constexpr OutputKind kind() const noexcept {
        return fixed_ ? OutputKind::Fixed : OutputKind::Negotiated;
    }

    [[nodiscard]] constexpr infra::OptRef<const Fact<OutputMode>> fixed_mode() const noexcept {
        return fixed_ ? infra::OptRef<const Fact<OutputMode>>{*fixed_}
                      : infra::OptRef<const Fact<OutputMode>>{};
    }

    [[nodiscard]] constexpr FactStanding standing() const noexcept {
        return fixed_ ? fixed_->standing() : FactStanding::Measured;
    }

private:
    constexpr OutputDecl() noexcept = default;

    constexpr explicit OutputDecl(Fact<OutputMode> mode) noexcept : fixed_(mode) {}

    std::optional<Fact<OutputMode>> fixed_;
};

}
