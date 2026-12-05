// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_load_token.h"
#include "boards/agilex5/agilex5_settled_load.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <span>

#include "infra/decimal_text.h"
#include "infra/hex_text.h"
#include "infra/parse_int.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "os/small_file.h"

namespace mister::boards::agilex5 {

namespace {

constexpr std::size_t kNonceDigits = 16;

[[nodiscard]] std::optional<infra::PathText> path_of(std::string_view view) noexcept {
    infra::PathText p;
    if (view.empty() || !p.assign(view))
        return std::nullopt;
    return p;
}

enum class Got : std::uint8_t { Absent, Failed, Text };

struct Attr {
    Got got = Got::Absent;
    std::array<char, 64> buf{};
    std::string_view text{};
};

[[nodiscard]] Attr read_attr(std::string_view path) noexcept {
    Attr a;
    const auto p = path_of(path);
    if (!p)
        return a;
    const auto r = os::read_small_file(p->c_str(), std::span<char>(a.buf));
    if (!r) {
        a.got = r.error().os_errno() == infra::Errno{ENOENT} ? Got::Absent : Got::Failed;
        return a;
    }
    if (r->size() >= a.buf.size()) {
        a.got = Got::Failed;
        return a;
    }
    a.got = Got::Text;
    a.text = infra::trim_line_end(std::string_view(r->data(), r->size()));
    return a;
}

}

std::optional<LoadToken> LoadToken::parse(std::string_view s) noexcept {
    const std::size_t dash = s.find('-');
    if (dash != kNonceDigits)
        return std::nullopt;
    const auto nonce = infra::parse_int<std::uint64_t>(s.substr(0, dash), infra::Radix::Hex);
    const auto count = infra::parse_int<std::uint64_t>(s.substr(dash + 1));
    if (!nonce || !count)
        return std::nullopt;
    return LoadToken{.nonce = LoaderNonce{*nonce}, .count = LoadCount{*count}};
}

LoadToken::Text LoadToken::text() const noexcept {
    Text t;
    (void)t.assign(nonce.text().c_str());
    (void)t.append("-");
    (void)t.append(count.text().c_str());
    return t;
}

Since compare(std::optional<LoadToken> recorded, const TokenRead& now) noexcept {
    const auto current = now.value();
    if (!recorded || !current || !(recorded->nonce == current->nonce))
        return Since::CannotTell;
    return recorded->count == current->count ? Since::SameLoad : Since::LoadedSince;
}

std::optional<LoadToken> TokenReads::own_load() const noexcept {
    const auto b = before.value();
    const auto a = after.value();
    if (!b || !a || !(a->nonce == b->nonce) || !(a->count == b->count.next()))
        return std::nullopt;
    return a;
}

TokenRead read_token(const hal::LoaderDecl& loader) noexcept {
    const Attr a = read_attr(loader.generation);
    if (a.got == Got::Absent)
        return TokenRead::absent();
    if (a.got == Got::Failed)
        return TokenRead::unreadable();
    const auto t = LoadToken::parse(a.text);
    return t ? TokenRead::of(*t) : TokenRead::unreadable();
}

namespace {

[[nodiscard]] bool says_boot_core_word(const hal::LoaderDecl& loader) noexcept {
    const auto p = path_of(loader.cmdline);
    if (!p)
        return false;
    constexpr std::size_t kCmdlineMax = 4096;
    std::array<char, kCmdlineMax> buf{};
    const auto r = os::read_small_file(p->c_str(), std::span<char>(buf));
    if (!r || r->size() >= buf.size())
        return false;
    std::string_view rest(r->data(), r->size());
    while (!rest.empty()) {
        const std::size_t start = rest.find_first_not_of(" \t\n");
        if (start == std::string_view::npos)
            break;
        rest.remove_prefix(start);
        const std::size_t end = std::min(rest.find_first_of(" \t\n"), rest.size());
        if (rest.substr(0, end) == loader.boot_core_word)
            return true;
        rest.remove_prefix(end);
    }
    return false;
}
}

bool boot_core_loaded(const hal::LoaderDecl& loader) noexcept {
    if (loader.boot_core_word.empty() || !says_boot_core_word(loader))
        return false;
    const auto token = read_token(loader).value();
    return token && token->count == LoadCount{};
}

bool base_paired_at_boot(const hal::LoaderDecl& loader) noexcept {
    return loader.boot_core_word.empty() || says_boot_core_word(loader);
}

ManagerState read_state(const hal::LoaderDecl& loader) noexcept {
    const Attr a = read_attr(loader.state);
    if (a.got != Got::Text)
        return ManagerState::Unreadable;
    if (a.text == "operating")
        return ManagerState::Operating;
    return a.text == "unknown" ? ManagerState::Unknown : ManagerState::Other;
}

CoreWitness core_witness(const hal::LoaderDecl& loader, ManagerState state) noexcept {
    if (state == ManagerState::Operating)
        return CoreWitness::Operating;
    if (state == ManagerState::Unknown && boot_core_loaded(loader))
        return CoreWitness::BootCoreUnknown;
    return CoreWitness::None;
}

void report_unknown_state(const hal::LoaderDecl& loader) noexcept {
    std::fprintf(
        stderr,
        "agilex5: the manager's state reads unknown (this kernel has loaded nothing); the "
        "boot loader's core is taken on %.*s and a zero load count\n",
        static_cast<int>(loader.boot_core_word.size()),
        loader.boot_core_word.data()
    );
}

SettledLoad read_settled(const hal::LoaderDecl& loader, os::IDelay& delay) noexcept {
    const TokenRead t0 = read_token(loader);
    const ManagerState s0 = read_state(loader);
    delay.sleep_for(SettledLoad::kInterval);
    const TokenRead t1 = read_token(loader);
    const ManagerState s1 = read_state(loader);
    return SettledLoad{s1, t0 == t1 && s0 == s1};
}

}
