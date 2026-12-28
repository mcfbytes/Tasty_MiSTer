// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/cd/saturn_ramcart.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>

#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "proto/types.h"
#include "svc/games_home.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::cores::cd {
namespace {

constexpr auto kLists = std::to_array<std::string_view>(
    {"saturn_ramcart_user.txt", "saturn_ramcart.txt"}
);

constexpr proto::FileSize kListMax{256 * 1024};

struct CartWord {
    std::string_view word;
    proto::RamCart cart;
};

constexpr auto kCartWords = std::to_array<CartWord>(
    {{"NONE", proto::RamCart::None}, {"1M", proto::RamCart::Dram1M}, {"4M", proto::RamCart::Dram4M}}
);

constexpr bool opens_comment(char c) noexcept {
    return c == '#' || c == ';';
}

template <class Ends>
std::string_view take_until(std::string_view& rest, Ends ends) noexcept {
    std::size_t at = 0;
    while (at < rest.size() && !ends(rest[at]))
        ++at;
    const std::string_view word = rest.substr(0, at);
    rest.remove_prefix(at);
    return word;
}

std::optional<proto::RamCart> ram_cart_in(std::string_view text, SaturnProduct game) noexcept {

    constexpr auto kEnds = [](char c) {
        return c == '\n' || c == '\r' || c == '\0';
    };
    while (!text.empty()) {
        if (const auto cart = ram_cart_on_line(take_until(text, kEnds), game))
            return cart;
        if (!text.empty())
            text.remove_prefix(1);
    }
    return std::nullopt;
}

}

bool SaturnProduct::is(std::string_view word) const noexcept {
    return infra::ieq(word, number);
}

std::optional<proto::RamCart> ram_cart_on_line(std::string_view line, SaturnProduct game) noexcept {
    constexpr std::string_view kUtf8Mark = "\xEF\xBB\xBF";
    if (line.starts_with(kUtf8Mark))
        line.remove_prefix(kUtf8Mark.size());
    std::string_view rest = infra::trim_start_matches(line, infra::ascii_space);
    if (rest.empty() || opens_comment(rest.front()))
        return std::nullopt;
    if (!game.is(take_until(rest, infra::ascii_space)))
        return std::nullopt;
    rest = infra::trim_start_matches(rest, infra::ascii_space);
    const std::string_view word = take_until(rest, [](char c) {
        return infra::ascii_space(c) || opens_comment(c);
    });
    rest = infra::trim_start_matches(rest, infra::ascii_space);
    if (!rest.empty() && !opens_comment(rest.front()))
        return std::nullopt;
    for (const CartWord& row : kCartWords)
        if (infra::ieq(word, row.word))
            return row.cart;
    return std::nullopt;
}

proto::RamCart ram_cart_of(const svc::Vfs& vfs, std::string_view home, SaturnProduct game) {
    if (game.number.empty())
        return proto::RamCart::None;
    const std::string dir = svc::find_games_dir(home, vfs);
    for (const std::string_view name : kLists) {
        const auto path = vfs.find_in({.dir = dir, .name = name});
        if (!path)
            continue;
        const auto bytes = svc::read_bounded(vfs, *path, kListMax);
        if (!bytes || proto::FileSize::of(std::span(*bytes)) >= kListMax)
            continue;
        if (const auto cart = ram_cart_in(infra::as_text(std::span(*bytes)), game))
            return *cart;
    }
    return proto::RamCart::None;
}

}
