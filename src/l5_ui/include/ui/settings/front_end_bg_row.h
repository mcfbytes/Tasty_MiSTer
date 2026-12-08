// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/hd/hd_osd_ask.h"
#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/page_id.h"
#include "ui/row.h"
#include "ui/settings/front_end_bg_door.h"
#include "ui/types.h"

namespace mister::ui {

struct PageContext;

inline constexpr std::string_view kFrontEndBgTitle = "Background";

[[nodiscard]] std::string_view front_end_bg_label(app::hd::FrontEndBg bg) noexcept;

[[nodiscard]] constexpr RowKey front_end_bg_row_key() noexcept {
    return push_row_key(PageId::HdBackgroundSheet);
}

class FrontEndBgRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit FrontEndBgRow(PageContext& ctx) noexcept : door_(ctx) {}

    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowCx&) const override;
    Transition select(const RowCx&) override;
    Transition step(CycleDir dir, const RowCx&) override;

private:
    FrontEndBgDoor door_;
};

}
