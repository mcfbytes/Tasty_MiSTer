// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/known_dac.h"

#include <array>
#include <charconv>
#include <limits>
#include <string_view>
#include <system_error>
#include <utility>

namespace mister::svc::video {

namespace {

constexpr char kComment = '#';
constexpr char kLineFeed = '\n';
constexpr char kCarriageReturn = '\r';
constexpr char kFieldSeparator = ',';
constexpr std::string_view kLineBreaks = "\r\n";

constexpr std::string_view kBlanks = " \t\v\f";
constexpr std::string_view kHexPrefixLower = "0x";
constexpr std::string_view kHexPrefixUpper = "0X";

enum class Radix : std::uint8_t { Decimal = 10, Hex = 16 };
constexpr char kCsyncOff = '0';
constexpr char kCsyncOn = '1';

constexpr std::size_t kSeparators = 4;

constexpr std::size_t kMakerOffset = 8;

struct BuiltinRow {
    EdidMakerId maker;
    DacRange range;
    std::string_view name;
};

constexpr std::array<BuiltinRow, 2> kBuiltinRows{{
    {kBuiltinFullRangeDac, DacRange::Full, "Full-range DAC (built-in)"},
    {kBuiltinLimitedRangeDac, DacRange::DacLimited, "Limited-range DAC (built-in)"},
}};
static_assert(kBuiltinRows.size() <= KnownDacTable::kMaxRows);

[[nodiscard]] std::string_view skip_blanks(std::string_view s) noexcept {
    const std::size_t at = s.find_first_not_of(kBlanks);
    return at == std::string_view::npos ? std::string_view{} : s.substr(at);
}

struct Leading {
    unsigned value = 0;
    bool whole = false;
};

[[nodiscard]] std::optional<Leading> leading_number(std::string_view s, Radix base) noexcept {
    const char* const end = s.data() + s.size();
    Leading out{};
    const auto [ptr, ec] = std::from_chars(s.data(), end, out.value, std::to_underlying(base));
    if (ec != std::errc{})
        return std::nullopt;
    out.whole = ptr == end;
    return out;
}

}

std::optional<EdidMakerId> EdidMakerId::from_hex(std::string_view text) noexcept {
    std::string_view s = skip_blanks(text);
    if (s.starts_with(kHexPrefixLower) || s.starts_with(kHexPrefixUpper))
        s.remove_prefix(kHexPrefixLower.size());
    const std::optional<Leading> n = leading_number(s, Radix::Hex);

    if (!n || !n->whole || n->value > std::numeric_limits<std::uint16_t>::max())
        return std::nullopt;
    return EdidMakerId{static_cast<std::uint16_t>(n->value)};
}

std::optional<EdidMakerId> edid_maker_id(std::span<const std::byte> edid) noexcept {

    if (edid.size() < kMakerOffset + sizeof(EdidMakerId))
        return std::nullopt;
    return EdidMakerId::from_bytes(edid.subspan(kMakerOffset).first<sizeof(EdidMakerId)>());
}

void KnownDacTable::append_file(std::string_view text) noexcept {
    TASTY_SEAT_BODY(KnownDacTable);
    std::string_view rest = text;

    while (!rest.empty() && !rows_.back()) {
        const std::size_t end = rest.find(kLineFeed);
        take_line_(rest.substr(0, end));
        if (end == std::string_view::npos)
            break;
        rest.remove_prefix(end + sizeof(kLineFeed));
    }
}

void KnownDacTable::take_line_(std::string_view line) noexcept {
    TASTY_SEAT_BODY(KnownDacTable);
    if (line.empty() || line.front() == kComment || line.front() == kCarriageReturn)
        return;
    std::array<std::string_view, kSeparators + 1> field{};
    std::string_view rest = line;
    for (std::size_t i = 0; i < kSeparators; ++i) {
        const std::size_t at = rest.find(kFieldSeparator);
        if (at == std::string_view::npos)
            return;
        field[i] = rest.substr(0, at);
        rest.remove_prefix(at + sizeof(kFieldSeparator));
    }
    field[kSeparators] = rest;
    const auto& [maker_field, range_field, audio_field, csync, name] = field;

    const std::optional<EdidMakerId> maker = EdidMakerId::from_hex(maker_field);
    if (!maker)
        return;
    const std::optional<Leading> limited = leading_number(skip_blanks(range_field), Radix::Decimal);
    if (!limited)
        return;
    const std::optional<DacRange> range = dac_range_of(limited->value);
    if (!range)
        return;

    std::optional<Leading> audio{};
    if (limited->whole)
        audio = leading_number(skip_blanks(audio_field), Radix::Decimal);

    KnownDac row{.maker = *maker, .range = *range, .audio_96k = audio && audio->value != 0};
    if (!csync.empty() && (csync.front() == kCsyncOff || csync.front() == kCsyncOn))
        row.composite_sync = csync.front() == kCsyncOn;
    (void)row.name.assign(name.substr(0, name.find_first_of(kLineBreaks)));

    for (std::optional<KnownDac>& held : rows_) {
        if (!held || held->maker == row.maker) {
            held = row;
            return;
        }
    }
}

void KnownDacTable::use_builtin_if_empty() noexcept {
    TASTY_SEAT_BODY(KnownDacTable);
    if (rows_.front())
        return;
    auto slot = rows_.begin();
    for (const BuiltinRow& b : kBuiltinRows) {
        KnownDac row{.maker = b.maker, .range = b.range};
        (void)row.name.assign(b.name);
        *slot++ = row;
    }
}

std::optional<KnownDac> KnownDacTable::match(EdidMakerId maker) const noexcept {
    TASTY_SEAT_BODY(KnownDacTable);
    for (const std::optional<KnownDac>& held : rows_) {
        if (!held)
            break;
        if (held->maker == maker)
            return held;
    }
    return std::nullopt;
}

}
