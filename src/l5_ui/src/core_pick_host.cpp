// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/core_pick_host.h"

#include "app/cmd_verb_sink.h"
#include "app/xml_kind.h"
#include "app/path_text.h"
#include "app/recents/recents_store.h"
#include "ui/browser_entry.h"
#include "ui/page_context.h"
#include "ui/settings/settings_port.h"

namespace mister::ui {

Transition CorePickHost::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(CorePickHost);
    return Transition::pop();
}

bool CorePickHost::deliver_pick_(std::string_view path, PageCall& at) {
    if (!at.ctx.route)
        return false;
    switch (app::xml_kind_of(path)) {
        case app::XmlKind::Mgl:
            return at.ctx.route->on(app::CmdVerb::Playlist{path});
        case app::XmlKind::Mra:
            return at.ctx.route->on(app::CmdVerb::LoadCore{path, app::CmdVerb::RbfOrMra::Mra});
        case app::XmlKind::Rbf:
            return at.ctx.route->on(app::CmdVerb::LoadCore{path, app::CmdVerb::RbfOrMra::Rbf});
    }
    return false;
}

Transition CorePickHost::on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(CorePickHost);
    if (path.empty()) {
        refusals_.add();
        return Transition::close_all();
    }

    if (at.ctx.settings && !at.ctx.settings->edits_sent_first()) {
        refusals_.add();
        return Transition{};
    }
    const app::recents::RecentsStore::ListId
        cores_list = app::recents::RecentsStore::ListId::cores();
    if (at.ctx.recents
        && !at.ctx.recents
                ->update(app::recents::RecentsStore::kNoCore, cores_list, path, e.altname)) {
        refusals_.add();
    }

    if (path.size() > app::PathText::kCapacity) {
        refusals_.add();
        return Transition::close_all();
    }
    if (!deliver_pick_(path, at))
        refusals_.add();
    return Transition::close_all();
}

}
