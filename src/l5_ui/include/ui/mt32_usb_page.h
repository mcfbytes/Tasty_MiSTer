// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/page.h"
#include "ui/types.h"

namespace mister::app {
class Mt32UsbDesk;
}

namespace mister::ui {

class Mt32UsbPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Item : std::uint8_t { Enable, Synth, Rom, Soundfont, Stereo, Reboot, Back, kCount };

    Mt32UsbPage() = default;
    Mt32UsbPage(const Mt32UsbPage&) = delete;
    Mt32UsbPage& operator=(const Mt32UsbPage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(Mt32UsbPage);
        return PageId::Mt32Usb;
    }

    void on_enter(PageContext& ctx) override;
    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

    MenuMask mask() const override;
    void set_selection(RowIndex i) override;
    RowIndex selection() const override;
    infra::Tally refusals() const noexcept override;

private:
    [[nodiscard]] bool selectable_(Item item) const noexcept;
    [[nodiscard]] std::string text_(Item item) const;

    infra::OptRef<app::Mt32UsbDesk> desk_{};
    Item sel_ = Item::Enable;
};

}
