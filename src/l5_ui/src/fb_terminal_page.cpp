// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/fb_terminal_page.h"

#include <linux/input-event-codes.h>

#include <cstddef>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

#include "app/crt_console.h"
#include "app/fb_terminal_host.h"
#include "app/hd/page_description.h"
#include "app/terminal_script.h"
#include "svc/types.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/script_launch.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using app::FbTerminalHost;
using app::TerminalPhase;
using app::TerminalScript;

constexpr std::string_view kNagTitle{"Information"};

constexpr std::string_view kNagLines[] = {
    "",
    "",
    "  If you see this, then you",
    "  need to modify MiSTer.ini",
    "",
    " Either disable framebuffer:",
    "       fb_terminal=0",
    "",
    "   or size it for CRT/VGA:",
    "       fb_terminal=2",
    "",
    "   or enable scaler on VGA:",
    "       vga_scaler=1",
    "",
    "",
    "",
};

std::optional<app::CrtConsole> crt_console_of(const infra::OptRef<FbTerminalHost>& host) {
    return host ? host->crt_console() : std::nullopt;
}

}

FbTerminalPage::FbTerminalPage(ScriptRequest script, infra::OptRef<FbTerminalHost> host) noexcept
    : ring_script_(static_cast<ScriptRequest&&>(script)),
      wrapper_(TerminalScript::for_user_script(ring_script_->argv0(), crt_console_of(host))),
      on_analog_(crt_console_of(host).has_value()) {}

FbTerminalPage::FbTerminalPage(
    const DocumentRequest& document,
    infra::OptRef<FbTerminalHost> host
) noexcept
    : wrapper_(TerminalScript::for_document(document.path(), crt_console_of(host))),
      on_analog_(crt_console_of(host).has_value()) {}

FbTerminalPage::FbTerminalPage(infra::OptRef<FbTerminalHost> host) noexcept
    : on_analog_(crt_console_of(host).has_value()) {}

void FbTerminalPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(FbTerminalPage);

    if (at.ctx.terminal)
        at.ctx.terminal->detach();
}

PageId FbTerminalPage::id() const {
    TASTY_SEAT_BODY(FbTerminalPage);
    return PageId::FbTerminal;
}

void FbTerminalPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(FbTerminalPage);
    if (!at.ctx.terminal) {
        phase_ = TerminalPhase::Failed;
        refusals_.add();
        return;
    }
    resumed_ = at.ctx.terminal->left_running();
    if (resumed_) {
        at.ctx.terminal->resume();
        phase_ = at.ctx.terminal->phase();
        return;
    }
    if (!wrapper_)
        return;
    const Ex<void> launched = at.ctx.terminal->launch(*wrapper_);
    if (!launched)
        refusals_.add();
    phase_ = launched ? at.ctx.terminal->phase() : TerminalPhase::Failed;
}

bool FbTerminalPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(FbTerminalPage);
    (void)out.page.title.assign(kNagTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    std::size_t line = 0;
    for (const RowIndex r : rows(kFullOsdRows)) {
        const std::string_view text = line < std::size(kNagLines) ? kNagLines[line] : "";
        PageRow row;
        row.classic = classic_row(osd_row_at(r.before()), text);
        if (!out.push(row))
            break;
        ++line;
    }
    return true;
}

bool FbTerminalPage::describe(app::hd::PageDescription&, const PageView&) const {
    TASTY_SEAT_BODY(FbTerminalPage);
    return false;
}

Transition FbTerminalPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(FbTerminalPage);

    if (resumed_ && phase_ != TerminalPhase::Ended && ev.buttons.intersects({UiEvent::Menu})) {
        if (at.ctx.terminal)
            at.ctx.terminal->leave();
        return Transition::pop();
    }
    if (phase_ != TerminalPhase::Ended)
        return Transition{};
    if (!ev.raw.is_release()) {
        pressed_since_end_ = pressed_since_end_ || !ev.held_on();
        return Transition{};
    }

    const bool menu_key = svc::EvdevCode::of(ev.raw) == svc::EvdevCode{KEY_F12};
    return pressed_since_end_ || menu_key ? finish_(at) : Transition{};
}

Transition FbTerminalPage::finish_(PageCall& at) {
    if (at.ctx.terminal)
        at.ctx.terminal->finish();
    return shows_document_() ? Transition::leave() : Transition::pop();
}

Transition FbTerminalPage::fall_back_(PageContext& ctx) {
    TASTY_SEAT_BODY(FbTerminalPage);
    if (!ring_script_)
        return Transition::pop();
    if (!ctx.launches.script) {
        refusals_.add();
        return Transition::pop();
    }
    return ctx.launches.script->open(PageId::ScriptRun, *ring_script_, true);
}

Transition FbTerminalPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(FbTerminalPage);
    if (phase_ == TerminalPhase::Failed)
        return fall_back_(at.ctx);
    if (!at.ctx.terminal) {
        phase_ = TerminalPhase::Failed;
        return fall_back_(at.ctx);
    }
    const TerminalPhase was = phase_;
    phase_ = at.ctx.terminal->phase();
    if (phase_ == TerminalPhase::Failed)
        return fall_back_(at.ctx);

    if (phase_ == TerminalPhase::Ended && shows_document_() && at.ctx.terminal->exited_clean())
        return finish_(at);
    if (phase_ == TerminalPhase::Detached)
        return Transition::pop();

    if (phase_ == TerminalPhase::Idle && (was != TerminalPhase::Idle || !wrapper_))
        return Transition::pop();
    return Transition{};
}

MenuMask FbTerminalPage::mask(const PageView&) const {
    TASTY_SEAT_BODY(FbTerminalPage);
    return MenuMask{};
}

PageFacts FbTerminalPage::facts() const {
    TASTY_SEAT_BODY(FbTerminalPage);
    PageFacts f{};
    f.keys = phase_ == TerminalPhase::Running ? PageKeys::Terminal : PageKeys::Menu;
    f.allows_global_hotkeys = false;
    f.wake_every_round = phase_ != TerminalPhase::Ended;
    f.osd_dark = on_analog_;
    return f;
}

bool FbTerminalPage::holds_live_script() const {
    TASTY_SEAT_BODY(FbTerminalPage);
    return phase_ == TerminalPhase::Starting || phase_ == TerminalPhase::Running;
}

bool FbTerminalPage::runs_a_process() const {
    TASTY_SEAT_BODY(FbTerminalPage);
    return phase_ == TerminalPhase::Starting || phase_ == TerminalPhase::Running;
}

infra::Tally FbTerminalPage::refusals() const noexcept {
    TASTY_SEAT_BODY(FbTerminalPage);
    return refusals_;
}

}
