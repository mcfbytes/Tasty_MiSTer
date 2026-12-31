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
#include "ui/missing_tool.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"
#include "ui/settings/help_docs_row.h"
#include "ui/still_running.h"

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

Transition DocsEntry::needs_console_(PageCall& at) {
    const infra::OptRef<ConfirmLaunch> confirm = at.ctx.launches.confirm;
    if (!confirm)
        return refuse_();
    ConfirmPage::Spec spec{};
    spec.title = kTitle;
    spec.body = kNeedsConsole;
    spec.choices = kExit;

    spec.unasked = ConfirmPage::Unasked::Leave;
    return confirm->open(PageId::Confirm, spec);
}

Transition DocsEntry::open(PageCall& at) {
    TASTY_SEAT_BODY(DocsEntry);
    if (!at.ctx.storage || !at.ctx.launches.browser)
        return refuse_();

    BrowserSession::Request browse = docs_browse(docs_folder_of(at.ctx));
    browsing_ = at.ctx.launches.browser->mint();
    browse.ask = browsing_;
    browse.policy.missing_lists_empty = true;
    return at.ctx.launches.browser->open(PageId::Browser, std::move(browse));
}

Transition DocsEntry::on_picked(const BrowserEntry&, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(DocsEntry);
    return show(path, at);
}

Transition DocsEntry::show(std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(DocsEntry);
    if (path.empty() || !at.ctx.storage)
        return refuse_();
    const PageLaunches& launches = at.ctx.launches;
    if (!at.ctx.session.console_view)
        return needs_console_(at);

    if (!at.ctx.sys.tools.has(app::ImageTool::Agetty)) {
        if (const std::optional<Transition> said = open_missing_tool_notice(
                at,
                app::ImageTool::Agetty
            ))
            return *said;
        return refuse_();
    }
    if (!launches.document)
        return refuse_();

    std::string file = path.starts_with('/')
        ? std::string{path}
        : std::string{at.ctx.storage->root_path()} + "/" + std::string{path};
    if (const std::optional<Transition>
            said = StillRunningNotice{.path = file, .place = NoticePlace::Over}.open(at))
        return *said;
    return launches.document->open(PageId::FbTerminal, DocumentRequest{std::move(file)});
}

Transition DocsEntry::on_cancel(PageCall& at) {
    TASTY_SEAT_BODY(DocsEntry);
    return at.ctx.session.front_end ? Transition::leave() : Transition::pop();
}

std::optional<Transition> DocsEntry::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(DocsEntry);
    const auto browsed = answer.answering<BrowseAnswer>(browsing_);
    if (!browsed)
        return std::nullopt;
    return deliver(*browsed, *this, at);
}

}
