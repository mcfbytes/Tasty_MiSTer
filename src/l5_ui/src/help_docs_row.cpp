// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/help_docs_row.h"

#include <optional>
#include <string>
#include <utility>

#include "app/core_name.h"
#include "app/docs_folders.h"
#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "infra/opt_ref.h"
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

constexpr std::string_view kDocExtensions = "TXTMD PDF";
constexpr std::string_view kNoDocs = "No docs folder on the card";
constexpr std::string_view kNoDocsValue = "No docs folder";

app::CoreName running_core(const PageContext& ctx) {
    if (!ctx.session.core_loaded || ctx.session.front_end)
        return {};
    const std::optional<app::SessionIdentity> held = ctx.identity.copy();
    return held ? held->core : app::CoreName{};
}

}

std::string docs_home_of(const IBrowseSource& storage, std::string_view core) {
    if (!core.empty()) {
        std::string dir = app::docs_dir_of(storage, core);
        if (!dir.empty())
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
    if (core.view().empty())
        return std::string{kDocsDir};
    if (ctx.storage) {
        std::string dir = app::docs_dir_of(*ctx.storage, core.view());
        if (!dir.empty())
            return dir;
    }
    return app::docs_of(core.view());
}

BrowserSession::Request docs_browse(std::string home) {
    BrowserSession::Request r;
    r.start_path = std::move(home);
    r.extensions = kDocExtensions;
    r.scan.include_dirs = true;
    r.policy.text_defaults = true;
    return r;
}

HelpDocsRow::HelpDocsRow(std::string_view label, const PageContext& ctx) {
    TASTY_SEAT_BODY(HelpDocsRow);
    (void)label_.assign(label);
    if (ctx.storage)
        home_ = docs_home_of(ctx);
}

std::string_view HelpDocsRow::why_greyed() const noexcept {
    TASTY_SEAT_BODY(HelpDocsRow);
    return home_.empty() ? kNoDocs : std::string_view{};
}

app::hd::PageDescription::Row HelpDocsRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(HelpDocsRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    r.label = label_;
    r.enabled = !home_.empty();
    if (!r.enabled)
        (void)r.value.assign(kNoDocsValue);
    return r;
}

Transition HelpDocsRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(HelpDocsRow);
    const infra::OptRef<BrowserLaunch> browser = cx.at.ctx.launches.browser;
    if (home_.empty() || !browser || !cx.at.ctx.storage)
        return Transition{};
    BrowserSession::Request r = docs_browse(home_);
    browsing_ = browser->mint();
    r.ask = browsing_;
    return browser->open(PageId::Browser, std::move(r));
}

std::optional<Transition> HelpDocsRow::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HelpDocsRow);
    const auto browsed = answer.answering<BrowseAnswer>(browsing_);
    if (!browsed)
        return std::nullopt;
    return deliver(*browsed, host_, at);
}

Transition HelpDocsRow::PickHost::on_picked(
    const BrowserEntry&,
    std::string_view path,
    PageCall& at
) {
    TASTY_SEAT_BODY(PickHost);
    const infra::OptRef<ReaderLaunch> reader = at.ctx.launches.reader;
    if (!reader || path.empty())
        return Transition{};
    return reader->open(PageId::HdReader, ReaderRequest::pick(path));
}

Transition HelpDocsRow::PickHost::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(PickHost);
    return Transition::pop();
}

}
