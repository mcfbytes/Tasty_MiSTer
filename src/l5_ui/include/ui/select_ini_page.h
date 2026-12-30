// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

#include "app/ini_cell.h"
#include "infra/seat.h"
#include "ui/page.h"

namespace mister::app {
class UiRequestRing;
}

namespace mister::ui {

class SelectIniPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    SelectIniPage() = default;

    PageId id() const override {
        TASTY_SEAT_BODY(SelectIniPage);
        return PageId::SelectIni;
    }

    void on_enter(PageCall& at) override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    Transition on_tick(PageCall& at) override;
    PageFacts facts() const override;

    [[nodiscard]] std::string row_text(proto::OsdRow row, const PageView& at) const;

    [[nodiscard]] bool offers(svc::IniChoice c, const PageView& at) const noexcept;

private:
    Transition leave_(PageCall& at);
    void switch_to_(svc::IniChoice c, PageCall& at);
};

}
