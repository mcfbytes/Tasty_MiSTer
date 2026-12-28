// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/docs_entry.h"

#include <array>
#include <string>
#include <utility>

#include "ui/browse_source.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/document_launch.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"
#include "ui/settings/help_docs_row.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "Help";

constexpr std::array<std::string_view, 15> kNeedsConsole{
    "",
    "",
    "",
    "",
    "",
    "",
    "        Help requires",
    "        fb_terminal=1",
    "",
    "",
    "",
    "",
    "",
    "",
    ""
};
constexpr std::array<std::string_view, 1> kExit{"            exit"};

}

Transition DocsEntry::refuse_() noexcept {
    refusals_.add();
    return Transition{};
}

Transition DocsEntry::needs_console_() {
    const infra::OptRef<ConfirmLaunch> confirm = ctx_->launches.confirm;
    if (!confirm)
        return refuse_();
    ConfirmPage::Spec spec{};
    spec.title = kTitle;
    spec.body = kNeedsConsole;
    spec.choices = kExit;
    spec.host = infra::OptRef<IConfirmHost>{notice_};
    return confirm->open(PageId::Confirm, spec);
}

Transition DocsEntry::open() {
    TASTY_SEAT_BODY(DocsEntry);
    if (!ctx_ || !ctx_->storage || !ctx_->launches.browser)
        return refuse_();

    BrowserSession::Request browse = docs_browse(docs_folder_of(*ctx_), *this);
    browse.policy.missing_lists_empty = true;
    return ctx_->launches.browser->open(PageId::Browser, std::move(browse));
}

Transition DocsEntry::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(DocsEntry);
    return show(path);
}

Transition DocsEntry::show(std::string_view path) {
    TASTY_SEAT_BODY(DocsEntry);
    if (path.empty() || !ctx_ || !ctx_->storage)
        return refuse_();
    const PageLaunches& launches = ctx_->launches;
    if (!ctx_->session.console_view)
        return needs_console_();
    if (!launches.document)
        return refuse_();

    std::string file = path.starts_with('/')
        ? std::string{path}
        : std::string{ctx_->storage->root_path()} + "/" + std::string{path};
    return launches.document->open(PageId::FbTerminal, DocumentRequest{std::move(file)});
}

Transition DocsEntry::on_cancel() {
    TASTY_SEAT_BODY(DocsEntry);
    return ctx_->session.front_end ? Transition::leave() : Transition::pop();
}

}
