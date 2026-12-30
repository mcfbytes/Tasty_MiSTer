// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/uart_modes.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/page.h"
#include "ui/serial_desk.h"
#include "ui/types.h"

namespace mister::ui {

class UartModePage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr RowIndex kExitRow{16};

    UartModePage() = default;
    UartModePage(const UartModePage&) = delete;
    UartModePage& operator=(const UartModePage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(UartModePage);
        return PageId::UartMode;
    }

    void on_enter(PageCall& at) override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    MenuMask mask(const PageView& at) const override;

    void set_selection(RowIndex i, PageCall&) override {
        TASTY_SEAT_BODY(UartModePage);
        sel_ = i;
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(UartModePage);
        return sel_;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(UartModePage);
        return desk_.refusals();
    }

private:
    [[nodiscard]] bool listed_(app::UartMode m, const PageView& at) const noexcept;

    SerialDesk desk_{};
    bool sni_offered_ = false;
    RowIndex sel_{};
};

}
