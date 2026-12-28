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

void CoresEntry::bind(PageContext& ctx) {
    TASTY_SEAT_BODY(CoresEntry);
    launches_ = infra::OptRef<PageLaunches>{ctx.launches};
    storage_ = ctx.storage;
    recents_ = ctx.recents;
    core_pick_.bind({.route = ctx.route, .recents = ctx.recents, .settings = ctx.settings});
}

Transition CoresEntry::open(PageContext& ctx, bool recents_first) {
    TASTY_SEAT_BODY(CoresEntry);
    bind(ctx);
    const infra::OptRef<BrowserLaunch> browser = browser_();
    if (!browser || !storage_) {
        refusals_.add();
        return Transition{};
    }
    BrowserSession::Request r;

    std::string last{ctx.ui_requests ? ctx.ui_requests->last_core_path() : std::string_view{}};
    if (last.empty() && ctx.menu.remember_last_core)
        last = remembered_core(*storage_);
    r.start_path = std::string{under_root(last, storage_->root_path())};
    r.extensions = "RBFMRAMGL";
    r.scan.cores_only = true;
    const app::recents::RecentsStore::ListId
        cores_list = app::recents::RecentsStore::ListId::cores();
    r.recents = cores_list;
    r.recents_first = recents_first;
    r.host = infra::opt_ref_of(static_cast<IBrowserHost*>(&core_pick_));
    if (recents_first) {

        if (!recents_ || recents_->load(app::recents::RecentsStore::kNoCore, cores_list).empty()) {
            refusals_.add();
            return Transition{};
        }
    }
    return browser->open(PageId::Browser, static_cast<BrowserSession::Request&&>(r));
}

}
