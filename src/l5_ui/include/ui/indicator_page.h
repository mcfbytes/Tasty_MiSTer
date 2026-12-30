// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "infra/seat.h"
#include "ui/indicator_badge.h"
#include "ui/indicator_board.h"
#include "ui/page.h"

namespace mister::ui {

class IndicatorPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    IndicatorPage() = default;

    PageId id() const override {
        TASTY_SEAT_BODY(IndicatorPage);
        return PageId::Indicators;
    }

    PageFacts facts() const override;

    MenuMask mask(const PageView&) const override {
        TASTY_SEAT_BODY(IndicatorPage);
        return MenuMask{};
    }

    bool walk(PageWalk&, const PageView&) const override {
        TASTY_SEAT_BODY(IndicatorPage);
        return false;
    }

    std::optional<proto::InfoWindow> info_window(const PageView& at) const override;
    app::InfoAnchor info_anchor(const PageView& at) const override;
    void render(OsdRenderer& out, const PageView& at) const override;

    Transition handle(const UiEvent&, PageCall&) override {
        TASTY_SEAT_BODY(IndicatorPage);
        return Transition{};
    }

private:
    [[nodiscard]] IndicatorBadge badge_(const PageView& at) const noexcept;
};

[[nodiscard]] std::unique_ptr<Page> make_indicator_page();

}
