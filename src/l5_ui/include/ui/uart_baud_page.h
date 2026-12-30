// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/page.h"
#include "ui/serial_desk.h"
#include "ui/types.h"

namespace mister::ui {

class UartBaudPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    UartBaudPage() = default;
    UartBaudPage(const UartBaudPage&) = delete;
    UartBaudPage& operator=(const UartBaudPage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(UartBaudPage);
        return PageId::UartBaud;
    }

    void on_enter(PageCall& at) override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    MenuMask mask(const PageView& at) const override;

    void set_selection(RowIndex i, PageCall&) override {
        TASTY_SEAT_BODY(UartBaudPage);
        sel_ = i;
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(UartBaudPage);
        return sel_;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(UartBaudPage);
        return desk_.refusals();
    }

private:
    [[nodiscard]] RowIndex exit_row_(const PageView& at) const noexcept;
    void pick_(SpeedList::Pick pos, PageCall& at);

    SerialDesk desk_{};
    RowIndex sel_{};
};

}
