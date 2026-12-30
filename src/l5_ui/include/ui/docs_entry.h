// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/ask_id.h"
#include "ui/browser_host.h"
#include "ui/page.h"

namespace mister::ui {

struct PageContext;

class DocsEntry final : private IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Transition open(PageCall& at);

    Transition show(std::string_view path, PageCall& at);

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(DocsEntry);
        return refusals_;
    }

private:
    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;
    Transition refuse_() noexcept;

    Transition needs_console_(PageCall& at);
    infra::Tally refusals_{};
    AskId browsing_{};
};

}
