// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <span>

#include "infra/prelude.h"
#include "proto/info_window.h"
#include "proto/types.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::proto {

class OsdSurface {
    TASTY_SEAT_MEDIATOR(Ui, RT);

public:
    static constexpr OsdRowCount kMaxRows{19};
    static constexpr unsigned kRowBytes = 256;
    static constexpr OsdRowCount kPageRows{16};

    static constexpr OsdRow kStatusRow = kPageRows.end();

    struct Row {
        std::uint8_t b[kRowBytes];
    };

    using InfoWindowCell = xthread::Telemetry<InfoWindow, SeatTag::Ui>;

    std::span<std::uint8_t> row(OsdRow r);
    std::span<const std::uint8_t> row(OsdRow r) const;

    void publish(OsdRow r) noexcept;

    infra::CellGen seq(OsdRow r) const noexcept;

    [[nodiscard]] std::uint32_t sample(OsdRow r, Row& dst) const noexcept;

    void publish_info_window(const InfoWindow& w) noexcept;

    [[nodiscard]] const InfoWindowCell& info_window_cell() const noexcept { return info_window_; }

    void clear() noexcept;

    void set_visible_rows(OsdRowCount n) noexcept;

    OsdRowCount visible_rows() const noexcept;

private:
    struct VisibleRows {
        OsdRowCount n;
    };

    struct Ui {
        OsdRowCells<std::array<std::uint8_t, kRowBytes>, kMaxRows.size()> rows{};
        InfoWindow last_info_window{};
    };

    xthread::Telemetry<VisibleRows, SeatTag::Ui> visible_rows_{};
    InfoWindowCell info_window_{};
    Ui ui_{};
    OsdRowCells<xthread::Telemetry<Row, SeatTag::Ui>, kMaxRows.size()> published_{};

    static_assert(
        std::atomic<std::uint32_t>::is_always_lock_free,
        "item bound item 2: the publish counter must be a plain "
        "load/store on the binding toolchain. A libatomic call on "
        "T-RT's flush path is a lock on the RT path."
    );
};

}
