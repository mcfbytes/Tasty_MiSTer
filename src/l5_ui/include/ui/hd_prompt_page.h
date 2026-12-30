// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

#include "app/hd/canvas_model.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/page.h"

namespace mister::ui {

class HdPromptPage : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Face {
        std::string_view title;
        std::string prompt;
        std::string_view footer;
        std::string help;
        app::hd::CanvasModel canvas{};
    };

    bool walk(PageWalk& out, const PageView& at) const override;
    bool describe(app::hd::PageDescription& out, const PageView& at) const override;

    PageFacts facts() const override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(HdPromptPage);
        return refusals_;
    }

protected:
    HdPromptPage() = default;
    HdPromptPage(const HdPromptPage&) = delete;
    HdPromptPage& operator=(const HdPromptPage&) = delete;

    [[nodiscard]] virtual Face face(const PageView& at) const = 0;

    [[nodiscard]] virtual bool finished() const noexcept = 0;

    void refuse_() noexcept { refusals_.add(); }

private:
    infra::Tally refusals_{};
};

}
