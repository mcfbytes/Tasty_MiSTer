// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/menu_parts.h"
#include "ui/options_lend.h"

namespace mister::ui {

struct PageContext;
class IOptionsSurface;

struct PageView {
    TASTY_SEAT_RESIDENT(Ui);
    const PageContext& ctx;
    const MenuParts& menu;
    infra::OptRef<const IOptionsSurface> desk{};
};

struct PageCall {
    TASTY_SEAT_RESIDENT(Ui);
    PageContext& ctx;
    MenuParts menu;
    infra::OptRef<OptionsLend> options{};

    [[nodiscard]] PageView view() const noexcept {
        TASTY_SEAT_BODY(PageCall);
        PageView out{ctx, menu};
        if (options)
            out.desk = infra::OptRef<const IOptionsSurface>{options->desk};
        return out;
    }
};

}
