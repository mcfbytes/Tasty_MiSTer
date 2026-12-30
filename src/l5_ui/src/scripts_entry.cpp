// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scripts_entry.h"

#include <string_view>
#include <utility>

#include "app/name_config.h"
#include "app/script_output.h"
#include "ui/core_port.h"
#include "ui/slot_starts.h"
#include "infra/opt_ref.h"
#include "ui/browse_source.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"

namespace mister::ui {

namespace {

constexpr std::string_view kScriptsWarningBody[] = {
    "",
    "         Attention:",
    " This is dangerous operation!",
    "",
    " Script has control over the",
    " whole system and may damage",
    " the files or settings, then",
    " MiSTer won't boot, so you",
    " will have to re-format the",
    " SD card and fill with files",
    " in order to use it again.",
    "",
    "  Do you want to continue?",
};
constexpr std::string_view kScriptsWarningChoices[] = {
    "            No",
    "            Yes",
    "  Yes, and don't ask again",
};

constexpr std::string_view kHdScriptsTitle = "Run a script?";
constexpr std::string_view kHdScriptsWarningBody[] = {
    "A script can change any file or setting on this system.",
    "A faulty one can leave MiSTer unable to start, and the SD card",
    "may then need to be formatted and set up again.",
    "",
    "Run only scripts you trust.",
};
constexpr std::string_view kHdScriptsWarningChoices[] = {
    "No",
    "Yes",
    "Yes, and don't ask again on this card",
};
constexpr RowIndex kConfirmCancel{0};
constexpr RowIndex kConfirmRememberScripts{2};

}

Transition ScriptsEntry::open(PageCall& at) {
    TASTY_SEAT_BODY(ScriptsEntry);
    if (at.ctx.names && at.ctx.names->scripts_confirm_skippable()) {
        std::optional<BrowserSession::Request> spec = arm_scripts_browser_(at);
        if (!spec)
            return Transition{};
        return at.ctx.launches.browser->open(PageId::Browser, std::move(*spec));
    }
    if (!at.ctx.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    ConfirmPage::Spec spec;
    if (session_.tree == OsdTree::Hd) {
        spec.title = kHdScriptsTitle;
        spec.body = kHdScriptsWarningBody;
        spec.choices = kHdScriptsWarningChoices;
        spec.initial = kConfirmCancel;
    } else {
        spec.title = "Warning!!!";
        spec.body = kScriptsWarningBody;
        spec.choices = kScriptsWarningChoices;
    }
    warned_ = at.ctx.launches.confirm->mint();
    spec.ask = warned_;
    return at.ctx.launches.confirm->open(PageId::Confirm, spec);
}

std::optional<Transition> ScriptsEntry::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(ScriptsEntry);
    if (const auto confirmed = answer.answering<ConfirmAnswer>(warned_))
        return deliver(*confirmed, *this, at);
    if (const auto browsed = answer.answering<BrowseAnswer>(browsing_))
        return deliver(*browsed, script_pick_, at);
    return std::nullopt;
}

std::optional<BrowserSession::Request> ScriptsEntry::arm_scripts_browser_(PageCall& at) {
    TASTY_SEAT_BODY(ScriptsEntry);
    const infra::OptRef<BrowserLaunch> browser = at.ctx.launches.browser;
    if (!browser || !at.ctx.storage) {
        refusals_.add();
        return std::nullopt;
    }
    BrowserSession::Request r;
    r.extensions = "SH";
    r.scan.include_dirs = true;

    r.home_path = "Scripts";
    r.games_dir.assign(session_.core_dir.view());
    browsing_ = browser->mint();
    r.ask = browsing_;

    if (at.ctx.slot_starts) {
        const proto::BindGeneration gen = at.ctx.core.conf_gen();
        r.start_path = std::string{
            at.ctx.slot_starts->get(gen, proto::FileRowId::file(proto::IoIndex{}))
        };
    }

    return r;
}

Transition ScriptsEntry::on_confirm(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(ScriptsEntry);
    if (choice == kConfirmCancel)
        return Transition::pop();
    if (choice == kConfirmRememberScripts) {

        if (!at.ctx.names || !at.ctx.names->remember_scripts_confirm())
            refusals_.add();
    }
    std::optional<BrowserSession::Request> spec = arm_scripts_browser_(at);
    if (!spec)
        return Transition::pop();
    return at.ctx.launches.browser->open(PageId::Browser, std::move(*spec), true);
}

}
