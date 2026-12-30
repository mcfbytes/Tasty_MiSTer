// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/cores_entry.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>

#include "app/recents/recents_store.h"
#include "app/ui_request_ring.h"
#include "infra/opt_ref.h"
#include "infra/path_parts.h"
#include "infra/path_text.h"
#include "svc/card_dirs.h"
#include "ui/browse_source.h"
#include "ui/browser_host.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"

namespace mister::ui {
namespace {

std::string_view under_root(std::string_view path, std::string_view root) noexcept {
    if (!path.starts_with('/'))
        return path;
    if (path.size() > root.size() && path.starts_with(root) && path[root.size()] == '/')
        return path.substr(root.size() + 1);
    return infra::basename(path);
}

[[nodiscard]] std::string remembered_core(const IBrowseSource& storage) {
    const std::optional<std::string> text = storage.read_text(
        svc::card_rel({svc::kConfigDir, svc::kLoadedCoreFile}),
        proto::FileSize{2 * (infra::kPathMax + 1)}
    );
    if (!text)
        return {};
    std::string_view rest{*text};
    const auto line = [&rest] {
        const std::size_t end = std::min(rest.find('\n'), rest.size());
        const std::string_view head = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        return head;
    };
    const std::string_view rbf = line();
    const std::string_view mra = line();
    return std::string{mra.empty() ? rbf : mra};
}

}

Transition CoresEntry::open(bool recents_first, PageCall& at) {
    TASTY_SEAT_BODY(CoresEntry);
    const infra::OptRef<BrowserLaunch> browser = at.ctx.launches.browser;
    if (!browser || !at.ctx.storage) {
        refusals_.add();
        return Transition{};
    }
    BrowserSession::Request r;

    std::string last{
        at.ctx.ui_requests ? at.ctx.ui_requests->last_core_path() : std::string_view{}
    };
    if (last.empty() && at.ctx.menu.remember_last_core)
        last = remembered_core(*at.ctx.storage);
    r.start_path = std::string{under_root(last, at.ctx.storage->root_path())};
    r.extensions = "RBFMRAMGL";
    r.scan.cores_only = true;
    const app::recents::RecentsStore::ListId
        cores_list = app::recents::RecentsStore::ListId::cores();
    r.recents = cores_list;
    r.recents_first = recents_first;
    browsing_ = browser->mint();
    r.ask = browsing_;
    if (recents_first) {

        if (!at.ctx.recents
            || at.ctx.recents->load(app::recents::RecentsStore::kNoCore, cores_list).empty()) {
            refusals_.add();
            return Transition{};
        }
    }
    return browser->open(PageId::Browser, static_cast<BrowserSession::Request&&>(r));
}

std::optional<Transition> CoresEntry::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(CoresEntry);
    const auto browsed = answer.answering<BrowseAnswer>(browsing_);
    if (!browsed)
        return std::nullopt;
    return deliver(*browsed, core_pick_, at);
}

}
