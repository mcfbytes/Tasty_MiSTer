// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/audio_filter_rows.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::ui {

class CoreAudioFilterRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    CoreAudioFilterRow() = default;

    bool shown(const RowView& cx) const override;
    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;

    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override {
        TASTY_SEAT_BODY(CoreAudioFilterRow);
        return filter_.answer(answer, at);
    }

    Transition step(CycleDir dir, const RowCx& cx) override;

private:
    AudioFilterRows filter_{};
};

}
