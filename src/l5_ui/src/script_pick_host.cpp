// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/script_pick_host.h"

#include <optional>
#include <string>

#include "ui/browse_source.h"
#include "ui/browser_entry.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"
#include "ui/script_launch.h"
#include "ui/core_port.h"
#include "ui/session_facts.h"
#include "ui/slot_starts.h"
#include "ui/still_running.h"

namespace mister::ui {

Transition ScriptPickHost::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(ScriptPickHost);
    return Transition::pop();
}

Transition ScriptPickHost::on_picked(const BrowserEntry&, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(ScriptPickHost);

    const infra::OptRef<ScriptLaunch> script = at.ctx.launches.script;
    if (!script || !at.ctx.storage || path.empty()) {
        refusals_.add();
        return Transition::pop();
    }

    if (at.ctx.slot_starts && at.ctx.session.fb_terminal && at.ctx.session.front_end) {
        const proto::BindGeneration gen = at.ctx.core.conf_gen();
        at.ctx.slot_starts->set(gen, proto::FileRowId::file(proto::IoIndex{}), path);
    }
    const std::string argv0 = std::string(at.ctx.storage->root_path()) + "/" + std::string(path);
    const PageId page = page_(at.view());
    if (page == PageId::FbTerminal)
        if (const std::optional<Transition>
                said = StillRunningNotice{.path = argv0, .place = NoticePlace::Instead}.open(at))
            return *said;
    return script->open(page, ScriptLaunch::Request::script(argv0), true);
}

PageId ScriptPickHost::page_(const PageView& at) const noexcept {
    if (at.ctx.session.console_view)
        return PageId::FbTerminal;
    if (at.ctx.session.tree == OsdTree::Hd)
        return PageId::HdScriptPane;
    return PageId::ScriptRun;
}

}
