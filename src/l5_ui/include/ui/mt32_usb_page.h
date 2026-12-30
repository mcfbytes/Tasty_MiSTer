// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "infra/seat.h"
#include "ui/mt32_usb_rows.h"
#include "ui/page.h"
#include "ui/types.h"

namespace mister::ui {

class Mt32UsbPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Item = Mt32UsbRows::Item;

    Mt32UsbPage() = default;
    Mt32UsbPage(const Mt32UsbPage&) = delete;
    Mt32UsbPage& operator=(const Mt32UsbPage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(Mt32UsbPage);
        return PageId::Mt32Usb;
    }

    void on_enter(PageCall& at) override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    MenuMask mask(const PageView& at) const override;
    void set_selection(RowIndex i, PageCall& at) override;
    RowIndex selection() const override;

private:
    [[nodiscard]] bool selectable_(Item item, const PageView& at) const noexcept;
    [[nodiscard]] std::string text_(Item item, const PageView& at) const;
    Item sel_ = Item::Enable;
};

}
