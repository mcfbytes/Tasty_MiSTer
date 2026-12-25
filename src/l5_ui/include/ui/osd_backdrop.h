// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "app/info_span.h"
#include "infra/seat.h"
#include "proto/osd_surface.h"
#include "proto/types.h"
#include "ui/osd_row_layout.h"

namespace mister::ui {

class OsdBackdrop {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr proto::OsdRowCount kRows = proto::OsdSurface::kPageRows - proto::kOneOsdRow;

    static constexpr std::size_t kColumns = proto::OsdSurface::kRowBytes - kSideStripeBytes;

    struct Pixel {
        app::InfoSpan column{};
        app::InfoSpan line{};
    };

    void clear() noexcept;

    void draw(proto::OsdRow row, std::span<const std::uint8_t> art) noexcept;

    void plot(Pixel at) noexcept;

    [[nodiscard]] std::span<const std::uint8_t> under(proto::OsdRow row) const noexcept;

private:
    proto::OsdRowCells<std::array<std::uint8_t, kColumns>, kRows.size()> rows_{};
};

}
