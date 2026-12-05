// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "hal/loader_decl.h"
#include "infra/decimal_text.h"
#include "infra/fixed_str.h"
#include "infra/hex_text.h"

namespace mister::boards::agilex5 {

struct LoaderNonce {
    std::uint64_t v = 0;

    [[nodiscard]] infra::HexText text() const noexcept {
        return infra::HexText::zero_padded(v, infra::HexCase::Lower);
    }

    friend constexpr bool operator==(LoaderNonce, LoaderNonce) = default;
};

struct LoadCount {
    std::uint64_t v = 0;

    [[nodiscard]] constexpr LoadCount next() const noexcept { return LoadCount{v + 1u}; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(LoadCount, LoadCount) = default;
};

struct LoadToken {
    LoaderNonce nonce;
    LoadCount count;
    static constexpr std::size_t kTextMax = 40;
    using Text = infra::FixedStr<kTextMax, infra::StrFit::Reject>;
    [[nodiscard]] static std::optional<LoadToken> parse(std::string_view s) noexcept;
    [[nodiscard]] Text text() const noexcept;
    friend constexpr bool operator==(LoadToken, LoadToken) = default;
};

struct TokenRead {
    enum class Found : std::uint8_t { Absent, Unreadable, Read };
    Found found = Found::Absent;
    LoadToken token{};

    [[nodiscard]] static TokenRead absent() noexcept { return {}; }

    [[nodiscard]] static TokenRead unreadable() noexcept { return {.found = Found::Unreadable}; }

    [[nodiscard]] static TokenRead of(LoadToken t) noexcept {
        return {.found = Found::Read, .token = t};
    }

    [[nodiscard]] std::optional<LoadToken> value() const noexcept {
        return found == Found::Read ? std::optional<LoadToken>{token} : std::nullopt;
    }

    friend bool operator==(const TokenRead&, const TokenRead&) = default;
};

struct TokenReads {
    TokenRead before;
    TokenRead after;

    [[nodiscard]] std::optional<LoadToken> own_load() const noexcept;
};

enum class Since : std::uint8_t { SameLoad, LoadedSince, CannotTell };
[[nodiscard]] Since compare(std::optional<LoadToken> recorded, const TokenRead& now) noexcept;

[[nodiscard]] TokenRead read_token(const hal::LoaderDecl& loader) noexcept;

[[nodiscard]] bool boot_core_loaded(const hal::LoaderDecl& loader) noexcept;

[[nodiscard]] bool base_paired_at_boot(const hal::LoaderDecl& loader) noexcept;

}
