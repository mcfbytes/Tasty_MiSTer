// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/front_end_bg_door.h"

#include "ui/page_call.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

using app::hd::FrontEndBg;

constexpr std::string_view
    kHelp = "Wallpaper only: menu.png or menu.jpg, else a random .png or .jpg in wallpapers/";
constexpr std::string_view kKeyLine = "status [3:1] - config/MENU.CFG";
constexpr std::string_view kOffFrontEnd = "Applies on the Menu core only";
constexpr std::string_view kNoTerminal = "Needs System > Developer > Console on display";
constexpr std::string_view kUnbound = "Not available in this menu";

}

std::optional<FrontEndBgOffer> FrontEndBgDoor::offer(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(FrontEndBgDoor);
    if (!at.ctx.front_end_bg || !at.ctx.link_tx)
        return std::nullopt;
    return at.ctx.front_end_bg->offer(at.ctx.session.front_end_live());
}

std::string_view FrontEndBgDoor::why(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(FrontEndBgDoor);
    const std::optional<FrontEndBgOffer> now = offer(at);
    if (!now)
        return kUnbound;
    switch (*now) {
        case FrontEndBgOffer::Offered:
            return {};
        case FrontEndBgOffer::OffFrontEnd:
            return kOffFrontEnd;
        case FrontEndBgOffer::NoTerminal:
            return kNoTerminal;
    }
    return kUnbound;
}

FrontEndBg FrontEndBgDoor::chosen(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(FrontEndBgDoor);
    return at.ctx.front_end_bg ? at.ctx.front_end_bg->chosen() : FrontEndBg::None;
}

Footnote FrontEndBgDoor::footnote(const PageView& at) const {
    TASTY_SEAT_BODY(FrontEndBgDoor);
    Footnote note{};
    const std::string_view reason = why(at);
    (void)note.help.assign(reason.empty() ? kHelp : reason);
    (void)note.key_line.assign(kKeyLine);
    return note;
}

bool FrontEndBgDoor::choose(FrontEndBg mode, PageCall& at) noexcept {
    TASTY_SEAT_BODY(FrontEndBgDoor);
    if (!at.ctx.front_end_bg || !at.ctx.link_tx)
        return false;
    return at.ctx.front_end_bg->choose(mode, at.ctx.session.front_end_live(), *at.ctx.link_tx);
}

}
