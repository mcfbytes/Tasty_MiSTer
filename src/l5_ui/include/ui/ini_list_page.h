// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <string>

#include "app/ini_cell.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/ini_catalog.h"
#include "ui/list_view.h"
#include "ui/page.h"

namespace mister::app {
class UiRequestRing;
}

namespace mister::ui {

class IniListPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit IniListPage(const app::IniCell& ini) noexcept : ini_(ini) {}

    IniListPage(const IniListPage&) = delete;
    IniListPage& operator=(const IniListPage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(IniListPage);
        return PageId::IniList;
    }

    void on_enter(PageContext& ctx) override;
    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;
    PageFacts facts() const override;

    MenuMask mask() const override {
        TASTY_SEAT_BODY(IniListPage);
        return MenuMask{};
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(IniListPage);
        return view_.viewport().selected;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(IniListPage);
        return refusals_;
    }

private:
    bool navigate_(const UiEvent& ev);
    void choose_();

    const app::IniCell& ini_;
    infra::OptRef<app::UiRequestRing> asks_{};
    svc::IniCatalog catalog_{};
    std::array<svc::IniChoice, svc::kMaxAltInis + 1> slots_{};
    ListView<svc::IniChoice> view_{{}};
    infra::Tally refusals_{};
};

}
