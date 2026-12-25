// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/help_docs_row.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "app/core_name.h"
#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "infra/opt_ref.h"
#include "infra/path_parts.h"
#include "ui/browse_source.h"
#include "ui/browser_entry.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"
#include "ui/reader_launch.h"
#include "ui/reader_request.h"

namespace mister::ui {
namespace {

constexpr std::string_view kDocsDir = "docs";
constexpr std::string_view kManualsDir = "Manuals";

constexpr std::string_view kDocExtensions = "TXTMD PDF";
constexpr std::array<std::string_view, 3> kManualExtensions{".md", ".txt", ".pdf"};
constexpr std::string_view kNoDocs = "No docs folder on the card";
constexpr std::string_view kNoDocsValue = "No docs folder";

std::string docs_of(std::string_view core) {
    return std::string{kDocsDir} + "/" + std::string{core};
}

app::CoreName running_core(const PageContext& ctx) {
    if (!ctx.session.core_loaded || ctx.session.front_end)
        return {};
    const std::optional<app::SessionIdentity> held = ctx.identity.copy();
    return held ? held->core : app::CoreName{};
}

}

std::string docs_home_of(const IBrowseSource& storage, std::string_view core) {
    if (!core.empty()) {
        std::string dir = docs_of(core);
        if (storage.dir_exists(dir))
            return dir;
    }
    if (storage.dir_exists(kDocsDir))
        return std::string{kDocsDir};
    return {};
}

std::string docs_home_of(const PageContext& ctx) {
    return docs_home_of(*ctx.storage, running_core(ctx).view());
}

std::string docs_folder_of(const PageContext& ctx) {
    const app::CoreName core = running_core(ctx);
    return core.view().empty() ? std::string{kDocsDir} : docs_of(core.view());
}

BrowserSession::Request docs_browse(std::string home, IBrowserHost& host) {
    BrowserSession::Request r;
    r.start_path = std::move(home);
    r.extensions = kDocExtensions;
    r.scan.include_dirs = true;
    r.policy.text_defaults = true;
    r.host = infra::OptRef<IBrowserHost>{host};
    return r;
}

std::optional<std::string> game_manual_of(const IBrowseSource& storage, HelpDocsRow::Game game) {
    const std::string_view stem = infra::stem(game.path);
    if (game.core.empty() || stem.empty())
        return std::nullopt;
    const std::string base = docs_of(game.core)
        + "/"
        + std::string{kManualsDir}
        + "/"
        + std::string{stem};
    for (const std::string_view ext : kManualExtensions) {
        std::string candidate = base + std::string{ext};
        if (storage.file_exists(candidate))
            return candidate;
    }
    return std::nullopt;
}

HelpDocsRow::HelpDocsRow(std::string_view label, PageContext& ctx) : ctx_(ctx), host_(ctx) {
    TASTY_SEAT_BODY(HelpDocsRow);
    (void)label_.assign(label);
    if (ctx_.storage)
        home_ = docs_home_of(ctx_);
}

std::string_view HelpDocsRow::why_greyed() const noexcept {
    TASTY_SEAT_BODY(HelpDocsRow);
    return home_.empty() ? kNoDocs : std::string_view{};
}

app::hd::PageDescription::Row HelpDocsRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(HelpDocsRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    r.label = label_;
    r.enabled = !home_.empty();
    if (!r.enabled)
        (void)r.value.assign(kNoDocsValue);
    return r;
}

Transition HelpDocsRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HelpDocsRow);
    const infra::OptRef<BrowserLaunch> browser = ctx_.launches.browser;
    if (home_.empty() || !browser || !ctx_.storage)
        return Transition{};
    return browser->open(PageId::Browser, docs_browse(home_, host_));
}

Transition HelpDocsRow::PickHost::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(PickHost);
    const infra::OptRef<ReaderLaunch> reader = ctx_.launches.reader;
    if (!reader || path.empty())
        return Transition{};
    return reader->open(PageId::HdReader, ReaderRequest::pick(path));
}

Transition HelpDocsRow::PickHost::on_cancel() {
    TASTY_SEAT_BODY(PickHost);
    return Transition::pop();
}

}
