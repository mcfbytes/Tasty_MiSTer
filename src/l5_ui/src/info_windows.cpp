// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/info_windows.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "ui/controller_port.h"
#include "ui/info_page.h"
#include "ui/page_context.h"
#include "ui/settings/settings_port.h"
#include "ui/status_port.h"

namespace mister::ui {

namespace {

using app::input::DeviceKind;
using app::input::RosterEntry;

std::string rate_text(app::FrameTicks rate) {
    constexpr std::int64_t kTenthsPerHertz = 10;
    constexpr std::chrono::nanoseconds kTenthsSpan = std::chrono::seconds{kTenthsPerHertz};
    constexpr std::int64_t kHalf = 2;
    const std::chrono::nanoseconds period = rate.period();
    const std::int64_t tenths = (kTenthsSpan + period / kHalf) / period;
    return std::to_string(tenths / kTenthsPerHertz)
        + "."
        + std::to_string(tenths % kTenthsPerHertz);
}

constexpr bool announces(DeviceKind kind) noexcept {
    switch (kind) {
        case DeviceKind::Keyboard:
        case DeviceKind::Mouse:
            return false;
        case DeviceKind::Gamepad:
        case DeviceKind::FightStick:
        case DeviceKind::Wheel:
        case DeviceKind::LightGun:
        case DeviceKind::Spinner:
        case DeviceKind::Other:
            break;
    }
    return true;
}

struct PlayerWord {
    svc::PlayerIndex player{};
    std::string_view word;
};

constexpr std::array<PlayerWord, svc::kMaxPlayers> kPlayerWords{{
    {svc::kPlayers[0], "P1"},
    {svc::kPlayers[1], "P2"},
    {svc::kPlayers[2], "P3"},
    {svc::kPlayers[3], "P4"},
    {svc::kPlayers[4], "P5"},
    {svc::kPlayers[5], "P6"},
}};

std::string_view player_word(svc::PlayerIndex player) noexcept {
    for (const PlayerWord& w : kPlayerWords)
        if (w.player == player)
            return w.word;
    return "P?";
}

std::string pad_line(const RosterEntry& e) {
    std::string line{player_word(*e.player)};
    line += ' ';
    if (e.kind == DeviceKind::Spinner)
        return line + "paddle/spinner";
    return line + std::string{e.name.view()};
}

std::string sanity_text(const svc::ParseLog& log) {
    constexpr std::uint8_t kOneError = 1;
    std::string out = std::to_string(log.count) + " INI Error";
    if (log.count > kOneError)
        out += 's';
    out += "\n---";
    for (const svc::ParseError& e : std::span{log.errors}.first(log.count)) {
        out += '\n';
        out += e.text.view();
        out += '\n';
    }
    return out;
}

}

std::unique_ptr<Page> InfoWindows::due(PageContext& ctx, bool menu_open) {
    TASTY_SEAT_BODY(InfoWindows);
    Sources seen{};
    if (ctx.video_geometry) {
        if (const auto g = geometry_reader_.take_if_changed(*ctx.video_geometry))
            geometry_ = *g;
        seen.video = geometry_;
    }
    if (ctx.controllers) {
        if (const app::input::DeviceRoster* r = ctx.controllers->roster())
            seen.roster = infra::OptRef<const app::input::DeviceRoster>{*r};
        seen.notice = ctx.controllers->take_notice();
    }
    if (ctx.status_port) {
        if (const app::IniProblems* p = ctx.status_port->ini_problems())
            seen.problems = infra::OptRef<const app::IniProblems>{*p};
    }
    if (ctx.settings)
        seen.sanity_check = ctx.settings->config().values().sanity_check != 0;
    seen.session = ctx.session.core_loaded || ctx.session.front_end;
    seen.core = ctx.session.core_dir;
    return due(seen, menu_open);
}

std::unique_ptr<Page> InfoWindows::due(const Sources& seen, bool menu_open) {
    TASTY_SEAT_BODY(InfoWindows);
    const std::optional<std::string> sanity = sanity_owed_(seen, menu_open);
    const std::optional<std::string> notice = notice_owed_(seen, menu_open);
    const std::optional<std::string> video = video_owed_(seen, menu_open);
    const std::optional<std::string> pads = pad_owed_(seen, menu_open);
    if (sanity)
        return make_text_info_page(*sanity, kSanityShown);
    if (notice)
        return make_text_info_page(*notice, kNoticeShown);
    if (video)
        return make_text_info_page(*video, knobs_.video);
    if (pads)
        return make_text_info_page(*pads, knobs_.controller);
    return nullptr;
}

std::optional<std::string> InfoWindows::sanity_owed_(const Sources& seen, bool menu_open) {
    const Session now{.bound = seen.session, .core = seen.core};
    const bool loaded = now.bound && session_ != now;
    session_ = now;
    if (!loaded || menu_open || !seen.sanity_check || !seen.problems)
        return std::nullopt;
    if (seen.problems->log.empty())
        return std::nullopt;
    return sanity_text(seen.problems->log);
}

std::optional<std::string> InfoWindows::notice_owed_(const Sources& seen, bool menu_open) const {
    if (!seen.notice || menu_open || seen.notice->text.empty())
        return std::nullopt;
    return std::string{seen.notice->text.view()};
}

std::optional<std::string> InfoWindows::video_owed_(const Sources& seen, bool menu_open) {
    if (!seen.video || !seen.video->valid)
        return std::nullopt;
    const app::VideoGeometryRecord& g = *seen.video;
    const CoreMode now{
        .size = {.width = g.width, .height = g.height},
        .interlaced = g.res.interlaced(),
        .rate = g.rate
    };
    if (mode_ == now)
        return std::nullopt;
    mode_ = now;
    if (menu_open || knobs_.video <= std::chrono::seconds::zero())
        return std::nullopt;
    std::string line = std::to_string(now.size.width) + "x" + std::to_string(now.size.height);
    if (now.interlaced)
        line += 'i';
    if (now.rate.known())
        line += " " + rate_text(now.rate) + "Hz";
    return line;
}

std::optional<std::string> InfoWindows::pad_owed_(const Sources& seen, bool menu_open) {
    if (!seen.roster)
        return std::nullopt;
    const app::input::DeviceRoster& roster = *seen.roster;

    for (std::optional<svc::KeyHash>& key : shown_)
        if (key && !roster.find(*key))
            key.reset();
    std::string text;
    for (const std::optional<RosterEntry>& e : roster.entries) {
        if (!e)
            break;
        if (!e->player || !announces(e->kind))
            continue;
        if (std::ranges::find(shown_, std::optional<svc::KeyHash>{e->key}) != shown_.end())
            continue;
        const auto free_slot = std::ranges::find_if(
            shown_,
            [](const std::optional<svc::KeyHash>& key) { return !key.has_value(); }
        );
        if (free_slot != shown_.end())
            *free_slot = e->key;
        if (menu_open || knobs_.controller <= std::chrono::seconds::zero())
            continue;
        if (!text.empty())
            text += '\n';
        text += pad_line(*e);
    }
    if (text.empty())
        return std::nullopt;
    return text;
}

}
