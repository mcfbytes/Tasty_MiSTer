// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/osd_close.h"
#include "infra/seat.h"
#include "ui/menu_model.h"
#include "ui/page_context.h"

namespace mister::fw {

class MenuClose final : public app::IOsdClose {
    TASTY_SEAT_RESIDENT(Ui);

public:
    MenuClose(ui::MenuModel& menu, ui::PageContext& ctx) noexcept : menu_(menu), ctx_(ctx) {}

    void close_osd() noexcept override {
        TASTY_SEAT_BODY(MenuClose);
        menu_.close_osd(ctx_);
    }

private:
    ui::MenuModel& menu_;
    ui::PageContext& ctx_;
};

}
