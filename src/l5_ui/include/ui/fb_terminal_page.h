// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/fb_terminal_host.h"
#include "app/terminal_script.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/document_request.h"
#include "ui/page.h"
#include "ui/script_request.h"

namespace mister::ui {

class FbTerminalPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    FbTerminalPage(ScriptRequest script, infra::OptRef<app::FbTerminalHost> host) noexcept;
    FbTerminalPage(
        const DocumentRequest& document,
        infra::OptRef<app::FbTerminalHost> host
    ) noexcept;

    explicit FbTerminalPage(infra::OptRef<app::FbTerminalHost> host) noexcept;

    PageId id() const override;
    void on_enter(PageCall& at) override;
    void on_exit(PageCall& at) noexcept override;
    bool walk(PageWalk& out, const PageView& at) const override;
    bool describe(app::hd::PageDescription& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    MenuMask mask(const PageView& at) const override;
    PageFacts facts() const override;
    bool holds_live_script() const override;
    bool runs_a_process() const override;
    infra::Tally refusals() const noexcept override;

private:
    Transition finish_(PageCall& at);

    Transition fall_back_(PageContext& ctx);

    [[nodiscard]] bool shows_document_() const noexcept {
        return wrapper_ && !ring_script_ && !resumed_;
    }

    app::TerminalPhase phase_ = app::TerminalPhase::Idle;

    bool resumed_ = false;

    bool pressed_since_end_ = false;

    std::optional<ScriptRequest> ring_script_{};

    std::optional<app::TerminalScript> wrapper_{};

    const bool on_analog_;
    infra::Tally refusals_{};
};

}
