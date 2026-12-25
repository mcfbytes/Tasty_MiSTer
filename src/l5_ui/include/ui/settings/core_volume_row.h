// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::app {
class AudioPump;
}

namespace mister::ui {

class CoreVolumeRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit CoreVolumeRow(app::AudioPump& audio) noexcept : audio_(audio) {}

    app::hd::PageDescription::Row describe(const RowCx&) const override;
    Transition select(const RowCx&) override;
    Transition step(CycleDir dir, const RowCx&) override;

    [[nodiscard]] std::string classic_text() const;

private:
    app::AudioPump& audio_;
};

}
