// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/confirm_host.h"
#include "ui/page.h"

namespace mister::ui {

struct PageContext;

class DocsEntry final : private IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void bind(PageContext& ctx) noexcept { ctx_ = infra::OptRef<PageContext>{ctx}; }

    Transition open();

    Transition show(std::string_view path);

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(DocsEntry);
        return refusals_;
    }

private:
    class Notice final : public IConfirmHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_confirm(RowIndex) override {
            TASTY_SEAT_BODY(Notice);
            return Transition::leave();
        }

        Transition on_cancel() override {
            TASTY_SEAT_BODY(Notice);
            return Transition::leave();
        }
    };

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;
    Transition refuse_() noexcept;

    Transition needs_console_();

    infra::OptRef<PageContext> ctx_{};
    Notice notice_{};
    infra::Tally refusals_{};
};

}
