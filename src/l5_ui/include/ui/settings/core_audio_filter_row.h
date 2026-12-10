// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/audio_filter_rows.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::app {
class AudioPump;
}

namespace mister::ui {

struct PageContext;

class CoreAudioFilterRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    CoreAudioFilterRow(app::AudioPump& audio, PageContext& ctx) noexcept;

    bool shown() const override;
    app::hd::PageDescription::Row describe(const RowCx&) const override;
    Transition select(const RowCx&) override;
    Transition step(CycleDir dir, const RowCx&) override;

private:
    app::AudioPump& audio_;
    AudioFilterRows filter_;
};

}
