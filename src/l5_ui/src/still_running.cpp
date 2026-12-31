// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/still_running.h"

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "app/fb_terminal_host.h"
#include "infra/byte_count.h"
#include "infra/path_parts.h"
#include "infra/seat.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/page_context.h"
#include "ui/page_id.h"
#include "ui/page_launches.h"
#include "ui/script_request.h"

namespace mister::ui {
namespace {

constexpr std::string_view kTitle = "Still running";
constexpr std::array<std::string_view, 1> kClassicChoice{"      Show its console"};
constexpr std::array<std::string_view, 1> kHdChoice{"Show its console"};

constexpr infra::ByteCount kClassicName = infra::ByteCount::of(27);

std::string name_of(std::string_view path) {
    if (path == ScriptRequest::linux_console().argv0())
        return "The Linux console";
    return std::string{infra::basename(path)};
}

std::vector<std::string> body_of(std::string_view path, OsdTree tree) {
    const std::string name = name_of(path);
    if (tree == OsdTree::Hd)
        return {name + " is still running.", "Pick again when it has ended."};
    return {
        "",
        " " + std::string{kClassicName.utf8_head_of(name)},
        " is still running.",
        "",
        " Pick again when it",
        " has ended.",
        ""
    };
}

}

std::optional<Transition> StillRunningNotice::open(PageCall& at) const {
    TASTY_SEAT_BODY(StillRunningNotice);
    if (!at.ctx.terminal || !at.ctx.launches.confirm)
        return std::nullopt;
    if (!at.ctx.terminal->left_running())
        return std::nullopt;
    const std::string_view runs = at.ctx.terminal->last_path();
    if (runs == path)
        return std::nullopt;
    const OsdTree tree = at.ctx.session.tree;
    ConfirmPage::Spec spec{};
    spec.title = kTitle;
    spec.body = body_of(runs, tree);
    spec.choices = tree == OsdTree::Hd ? kHdChoice : kClassicChoice;
    spec.unasked = ConfirmPage::Unasked::ShowConsole;
    return at.ctx.launches.confirm
        ->open(PageId::Confirm, std::move(spec), place == NoticePlace::Instead);
}

}
