// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/ask_id.h"
#include "ui/browser_session.h"
#include "ui/confirm_host.h"
#include "ui/page.h"
#include "ui/page_launches.h"
#include "ui/script_pick_host.h"
#include "ui/session_facts.h"

namespace mister::app {
class IBrowseSource;
class NameConfig;
}

namespace mister::ui {

using IBrowseSource = app::IBrowseSource;

struct BrowserLaunch;
struct PageContext;

class ScriptsEntry final : private IConfirmHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit ScriptsEntry(const SessionFacts& session) noexcept : session_(session) {}

    Transition open(PageCall& at);

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    void on_facts(const SessionFacts& session) noexcept { session_ = session; }

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(ScriptsEntry);
        return refusals_.sum(script_pick_.refusals());
    }

private:
    std::optional<BrowserSession::Request> arm_scripts_browser_(PageCall& at);

    Transition on_cancel(PageCall&) override {
        TASTY_SEAT_BODY(ScriptsEntry);
        return Transition::pop();
    }

    Transition on_confirm(RowIndex choice, PageCall& at) override;

    SessionFacts session_{};
    infra::Tally refusals_{};
    AskId warned_{};
    AskId browsing_{};
    ScriptPickHost script_pick_{};
};

}
