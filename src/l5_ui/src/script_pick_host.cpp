// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/script_pick_host.h"

#include <string>

#include "ui/browse_source.h"
#include "ui/browser_entry.h"
#include "ui/page_launches.h"
#include "ui/script_launch.h"
#include "ui/core_port.h"
#include "ui/session_facts.h"
#include "ui/slot_starts.h"

namespace mister::ui {

void ScriptPickHost::bind(Borrows b) noexcept {
    TASTY_SEAT_BODY(ScriptPickHost);
    b_ = b;
}

Transition ScriptPickHost::on_cancel() {
    TASTY_SEAT_BODY(ScriptPickHost);
    return Transition::pop();
}

Transition ScriptPickHost::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(ScriptPickHost);

    const infra::OptRef<ScriptLaunch> script = b_.launches ? b_.launches->script
                                                           : infra::OptRef<ScriptLaunch>{};
    if (!script || !b_.storage || path.empty()) {
        refusals_.add();
        return Transition::pop();
    }

    if (b_.starts && b_.session && b_.session->fb_terminal) {
        const proto::BindGeneration gen = b_.core ? b_.core->conf_gen() : proto::BindGeneration{};
        b_.starts->set(gen, proto::FileRowId::file(proto::IoIndex{}), path);
    }
    const std::string argv0 = std::string(b_.storage->root_path()) + "/" + std::string(path);
    return script->open(page_(), ScriptLaunch::Request::script(argv0), true);
}

PageId ScriptPickHost::page_() const noexcept {
    if (!b_.session)
        return PageId::ScriptRun;
    if (b_.session->console_view)
        return PageId::FbTerminal;
    if (b_.session->tree == OsdTree::Hd && b_.script_output)
        return PageId::HdScriptPane;
    return PageId::ScriptRun;
}

}
