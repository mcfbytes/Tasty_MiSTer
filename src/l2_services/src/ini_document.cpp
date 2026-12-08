// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/ini_document.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/message_sum.h"
#include "svc/config.h"
#include "svc/config/setting_traits.h"
#include "svc/config_snapshot.h"
#include "svc/option_codec.h"

namespace mister::svc {
namespace {

using LineKind = IniDocument::LineKind;
using Line = IniDocument::Line;

constexpr std::size_t kIniLineSize = 1024;
constexpr char kSectionStart = '[';
constexpr char kSectionEnd = ']';
constexpr char kInclSection = '+';
constexpr char kCommentChar = ';';
constexpr char kLineEnd = '\n';
constexpr char kCarriageReturn = '\r';
constexpr char kAssign = '=';
constexpr char kWildcard = '*';
constexpr char kDecimalPoint = '.';
constexpr char kSizeSeparator = 'x';
constexpr char kRefreshSeparator = '@';
constexpr char kMinus = '-';
constexpr std::string_view kHexPrefix = "0x";
constexpr std::string_view kCrLf = "\r\n";
constexpr std::string_view kLf = "\n";

constexpr std::string_view kGlobalSection = "MiSTer";
constexpr std::string_view kVideoSection = "video";

constexpr int kDecimalRadix = 10;
constexpr int kHexRadix = 16;
constexpr std::int64_t kTenthsPerUnit = 10;

[[nodiscard]] constexpr bool is_blank(char c) noexcept {
    return c == ' ' || c == '\t';
}

struct Lexed {
    std::string text;
    std::vector<std::size_t> at;
    bool eof = false;

    [[nodiscard]] char first() const noexcept { return text.empty() ? '\0' : text.front(); }
};

[[nodiscard]] Lexed lex(std::string_view raw) {
    Lexed out;
    bool ignore = false;
    bool skip = true;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c == '\0') {
            out.eof = true;
            break;
        }
        if (!is_blank(c))
            skip = false;
        if (out.text.size() >= kIniLineSize - 1 || c == kCommentChar)
            ignore = true;
        if (config_parser::admits(c) && !ignore && !skip) {
            out.text.push_back(c);
            out.at.push_back(i);
        }
    }
    while (!out.text.empty() && is_blank(out.text.back())) {
        out.text.pop_back();
        out.at.pop_back();
    }
    return out;
}

struct KeyValue {
    std::string_view key;
    std::size_t value_at = 0;
};

[[nodiscard]] std::optional<KeyValue> split(std::string_view kept) noexcept {
    std::size_t i = 0;
    for (;; ++i) {
        if (i == kept.size())
            return std::nullopt;
        if (kept[i] == kAssign || is_blank(kept[i]))
            break;
    }
    KeyValue kv{.key = kept.substr(0, i), .value_at = i + 1};
    const auto separator = [](char c) {
        return c == kAssign || is_blank(c);
    };
    while (kv.value_at < kept.size() && separator(kept[kv.value_at]))
        ++kv.value_at;
    return kv;
}

[[nodiscard]] std::string_view header_name(std::string_view kept) noexcept {
    const std::string_view body = kept.substr(1);
    return body.substr(0, body.find(kSectionEnd));
}

[[nodiscard]] bool is_video_header(std::string_view name) noexcept {
    const std::size_t eq = name.rfind(kAssign);
    return eq != std::string_view::npos
        && infra::icompare_n(name, kVideoSection, infra::ByteCount{eq}) == 0;
}

[[nodiscard]] std::string_view content_of(std::string_view text, const Line& l) noexcept {
    std::string_view bytes = text.substr(l.at, l.size);
    if (!bytes.empty() && bytes.back() == kLineEnd)
        bytes.remove_suffix(1);
    return bytes;
}

[[nodiscard]] std::pair<std::size_t, std::size_t> raw_span(
    const Lexed& lx,
    std::size_t first,
    std::size_t count
) noexcept {
    if (count == 0) {
        const std::size_t at = first < lx.at.size() ? lx.at[first] : lx.at[first - 1] + 1;
        return {at, at};
    }
    return {lx.at[first], lx.at[first + count - 1] + 1};
}

[[nodiscard]] std::pair<std::size_t, std::size_t> value_span(const Lexed& lx) noexcept {
    const std::optional<KeyValue> kv = split(lx.text);
    const std::size_t at = kv ? kv->value_at : lx.text.size();
    return raw_span(lx, at, lx.text.size() - at);
}

[[nodiscard]] bool comments_key(std::string_view content, std::string_view key) noexcept {
    std::size_t i = 0;
    while (i < content.size() && is_blank(content[i]))
        ++i;
    if (i == content.size() || content[i] != kCommentChar)
        return false;
    ++i;
    while (i < content.size() && is_blank(content[i]))
        ++i;
    const std::string_view rest = content.substr(i);
    if (!infra::istarts_with(rest, key))
        return false;
    std::size_t j = key.size();
    while (j < rest.size() && is_blank(rest[j]))
        ++j;
    return j < rest.size() && rest[j] == kAssign;
}

[[nodiscard]] bool commented(std::string_view content) noexcept {
    const auto first = std::ranges::find_if_not(content, is_blank);
    return first != content.end() && *first == kCommentChar;
}

[[nodiscard]] std::string target_of(const IniScope& scope) {
    switch (scope.kind()) {
        case IniScope::Kind::Global:
            return std::string{kGlobalSection};
        case IniScope::Kind::Core:
            return std::string{scope.core_name().value_or(IniCoreName{}).view()};
        case IniScope::Kind::VideoMode: {
            const IniScope::VideoMode mode = scope.video_mode().value_or(IniScope::VideoMode{});
            std::string name{kVideoSection};
            name += kAssign;
            name += std::to_string(mode.resolution().width);
            name += kSizeSeparator;
            name += std::to_string(mode.resolution().height);
            if (const auto hz = mode.refresh()) {
                name += kRefreshSeparator;
                name += std::to_string(hz->whole_hertz());
                name += kDecimalPoint;
                name += std::to_string(hz->tenth());
            }
            return name;
        }
        case IniScope::Kind::kCount:
            break;
    }
    return {};
}

[[nodiscard]] bool scope_allowed(ScopeRule rule, IniScope::Kind kind) noexcept {
    if (kind == IniScope::Kind::kCount)
        return false;
    switch (rule) {
        case ScopeRule::GlobalOnly:
            return kind == IniScope::Kind::Global;
        case ScopeRule::AnySection:
            return true;
        case ScopeRule::CoreSectionsOnly:
            return kind == IniScope::Kind::Core;
    }
    return false;
}

[[nodiscard]] bool names_a_row(SettingId id) noexcept {
    return infra::ordinal(id) < kSettingCount;
}

enum class Radix : std::uint8_t { Decimal, Hex, Tenths, Text };

struct Dialect {
    Radix radix = Radix::Text;
    bool list = false;
    std::int64_t low = 0;
    std::int64_t high = 0;
    std::size_t text_max = 0;
};

[[nodiscard]] Radix radix_of(OptionType t) noexcept {
    switch (t) {
        case OptionType::U8:
        case OptionType::U16:
        case OptionType::U32:
        case OptionType::I32:
        case OptionType::I8:
        case OptionType::I16:
        case OptionType::Array:
            return Radix::Decimal;
        case OptionType::Hex8:
        case OptionType::Hex16:
        case OptionType::Hex32:
        case OptionType::Hex32Arr:
            return Radix::Hex;
        case OptionType::F32:
            return Radix::Tenths;
        case OptionType::Str:
        case OptionType::StrArr:
            return Radix::Text;
    }
    return Radix::Text;
}

[[nodiscard]] Dialect dialect_of(const Option& o) noexcept {
    const Radix radix = radix_of(o.type);
    const std::int64_t unit = radix == Radix::Tenths ? kTenthsPerUnit : 1;
    switch (codec_for(o.type).shape) {
        case FieldShape::Scalar:
            return Dialect{
                .radix = radix,
                .low = o.shape.as_int().min * unit,
                .high = o.shape.as_int().max * unit
            };
        case FieldShape::CountedU32:
            return Dialect{
                .radix = radix,
                .list = true,
                .low = o.shape.as_int().min,
                .high = o.shape.as_int().max
            };
        case FieldShape::String:
            return Dialect{.text_max = static_cast<std::size_t>(o.shape.as_str().max - 1)};
        case FieldShape::StringSlots:
            return Dialect{
                .list = true,
                .text_max = static_cast<std::size_t>(o.shape.as_strarr().max - 1)
            };
        case FieldShape::Inert:
            break;
    }
    return Dialect{};
}

[[nodiscard]] bool reader_keeps(std::string_view v) noexcept {
    if (!v.empty() && (v.front() == kAssign || is_blank(v.front()) || is_blank(v.back())))
        return false;
    return std::ranges::all_of(v, [](char c) { return config_parser::admits(c); });
}

[[nodiscard]] bool all_digits(std::string_view s, int radix) noexcept {
    const auto digit = [radix](char c) {
        if (c >= '0' && c <= '9')
            return true;
        const char l = infra::ascii_lower(c);
        return radix == kHexRadix && l >= 'a' && l <= 'f';
    };
    return !s.empty() && std::ranges::all_of(s, digit);
}

[[nodiscard]] std::optional<std::int64_t> parsed(std::string_view s, int radix) noexcept {
    std::int64_t n = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n, radix);
    if (ec != std::errc{} || end != s.data() + s.size())
        return std::nullopt;
    return n;
}

[[nodiscard]] std::optional<std::int64_t> canonical_decimal(std::string_view s) noexcept {
    const bool negative = !s.empty() && s.front() == kMinus;
    const std::string_view digits = negative ? s.substr(1) : s;
    if (!all_digits(digits, kDecimalRadix) || (digits.size() > 1 && digits.front() == '0'))
        return std::nullopt;
    const std::optional<std::int64_t> n = parsed(digits, kDecimalRadix);
    if (!n)
        return std::nullopt;
    return negative ? -*n : *n;
}

[[nodiscard]] std::optional<std::int64_t> number_in_text(std::string_view s, Radix radix) noexcept {
    switch (radix) {
        case Radix::Decimal:
            return canonical_decimal(s);
        case Radix::Hex: {

            if (!infra::istarts_with(s, kHexPrefix))
                return canonical_decimal(s);
            const std::string_view digits = s.substr(kHexPrefix.size());
            if (!all_digits(digits, kHexRadix))
                return std::nullopt;
            return parsed(digits, kHexRadix);
        }
        case Radix::Tenths: {
            const std::size_t dot = s.find(kDecimalPoint);
            const std::string_view whole = s.substr(0, dot);
            const std::optional<std::int64_t> w = canonical_decimal(whole);
            if (!w)
                return std::nullopt;
            std::int64_t tenth = 0;
            if (dot != std::string_view::npos) {
                const std::string_view frac = s.substr(dot + 1);
                if (frac.size() != 1 || !all_digits(frac, kDecimalRadix))
                    return std::nullopt;
                tenth = frac.front() - '0';
            }
            const bool negative = whole.starts_with(kMinus);
            return *w * kTenthsPerUnit + (negative ? -tenth : tenth);
        }
        case Radix::Text:
            break;
    }
    return std::nullopt;
}

[[nodiscard]] std::string digits_of(std::int64_t n, int radix) {
    std::array<char, 24> buf{};
    const auto [end, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), n, radix);
    if (ec != std::errc{})
        return {};
    return std::string(buf.data(), end);
}

[[nodiscard]] std::string format_number(std::int64_t n, Radix radix) {
    std::string out;
    switch (radix) {
        case Radix::Decimal:
            out += digits_of(n, kDecimalRadix);
            break;
        case Radix::Hex:
            out += kHexPrefix;
            out += digits_of(n, kHexRadix);
            break;
        case Radix::Tenths: {
            if (n < 0)
                out += kMinus;
            const std::int64_t magnitude = n < 0 ? -n : n;
            out += digits_of(magnitude / kTenthsPerUnit, kDecimalRadix);
            out += kDecimalPoint;
            out += digits_of(magnitude % kTenthsPerUnit, kDecimalRadix);
            break;
        }
        case Radix::Text:
            break;
    }
    return out;
}

[[nodiscard]] bool off_ladder(SettingId id, SettingNumber n, const Dialect& d) noexcept {
    if (d.list)
        return false;
    const SettingTraits& t = traits_of(id);
    const bool numeric = t.shape == ValueShape::Integer
        || t.shape == ValueShape::Decimal
        || t.shape == ValueShape::Hex;
    return numeric && t.ladder.declared && !t.ladder.admits(n);
}

[[nodiscard]] bool off_ladder(SettingId id, std::int64_t wide, const Dialect& d) noexcept {
    const std::optional<SettingNumber> n = SettingNumber::of_wide(wide);
    if (n)
        return off_ladder(id, *n, d);
    return !d.list && traits_of(id).ladder.declared;
}

[[nodiscard]] std::string spelled_key(SettingId id) {
    std::string key{option_of(id).name};
    std::ranges::transform(key, key.begin(), infra::ascii_lower);
    return key;
}

[[nodiscard]] std::string_view eol_of(std::string_view text) noexcept {
    const std::size_t nl = text.find(kLineEnd);
    return nl != std::string_view::npos && nl > 0 && text[nl - 1] == kCarriageReturn ? kCrLf : kLf;
}

struct Placement {
    std::vector<std::size_t> keyed;
    std::optional<std::size_t> anchor;
};

[[nodiscard]] Placement placement_of(
    std::string_view text,
    std::span<const Line> lines,
    SettingId id,
    std::string_view target
) {
    Placement p;
    const std::string key = spelled_key(id);
    bool in = false;
    std::optional<std::size_t> header;
    std::optional<std::size_t> last_assignment;
    std::optional<std::size_t> example;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Line& l = lines[i];
        if (l.kind == LineKind::Header) {
            in = infra::ieq(header_name(lex(content_of(text, l)).text), target);
            if (in) {
                header = i;
                last_assignment.reset();
                example.reset();
            }
            continue;
        }
        if (!in)
            continue;
        if (l.kind == LineKind::Assignment) {
            last_assignment = i;
            if (l.key == id)
                p.keyed.push_back(i);
        } else if (l.kind == LineKind::Comment && comments_key(content_of(text, l), key)) {
            example = i;
        }
    }
    if (example)
        p.anchor = example;
    else if (last_assignment)
        p.anchor = last_assignment;
    else
        p.anchor = header;
    return p;
}

[[nodiscard]] std::optional<std::size_t> first_section_line(std::span<const Line> lines) noexcept {
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (lines[i].kind == LineKind::Header || lines[i].kind == LineKind::Include)
            return i;
    return std::nullopt;
}

struct Splice {
    std::vector<std::size_t> deleted;
    std::optional<std::size_t> replace_at;
    std::string replacement;
    std::optional<std::size_t> insert_after;
    bool new_section = false;
    std::optional<std::size_t> section_before;
    std::string new_line;
};

[[nodiscard]] std::string spliced(
    std::string_view text,
    std::span<const Line> lines,
    std::string_view target,
    const Splice& s
) {
    const std::string_view eol = eol_of(text);
    std::string out;
    out.reserve(text.size() + s.new_line.size() + target.size() + 4 * eol.size());
    const auto end_line = [&out, eol] {
        if (!out.empty() && out.back() != kLineEnd)
            out += eol;
    };
    const auto new_section = [&out, &s, target, eol] {
        out += kSectionStart;
        out += target;
        out += kSectionEnd;
        out += eol;
        out += s.new_line;
        out += eol;
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (s.new_section && s.section_before == i) {
            end_line();
            new_section();
        }
        if (std::ranges::binary_search(s.deleted, i))
            continue;
        if (s.replace_at == i)
            out += s.replacement;
        else
            out += text.substr(lines[i].at, lines[i].size);
        if (s.insert_after == i) {
            end_line();
            out += s.new_line;
            out += eol;
        }
    }
    if (s.new_section && !s.section_before) {
        end_line();
        new_section();
    }
    return out;
}

[[nodiscard]] std::string with_value(std::string_view text, const Line& l, std::string_view value) {
    const std::string_view bytes = text.substr(l.at, l.size);
    const auto [from, to] = value_span(lex(content_of(text, l)));
    std::string out{bytes.substr(0, from)};
    out += value;
    out += bytes.substr(to);
    return out;
}

struct InForce {
    std::size_t line = 0;
    std::size_t header = 0;
    SectionMatch match = SectionMatch::NoMatch;
};

struct PassRead {
    std::optional<InForce> last;
    bool saw_video = false;
    bool used_video = false;
};

[[nodiscard]] PassRead read_pass(
    std::string_view text,
    std::span<const Line> lines,
    SettingId id,
    const config_parser::PassNames& names
) {
    PassRead r;
    bool section = false;
    std::size_t header = 0;
    SectionMatch match = SectionMatch::NoMatch;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Line& l = lines[i];

        if (l.kind == LineKind::Header || (l.kind == LineKind::Include && !section)) {
            const Lexed lx = lex(content_of(text, l));
            const SectionMatch m = config_parser::match_section(lx.text, names);
            if (m == SectionMatch::VideoQualified || m == SectionMatch::VideoUnqualified) {
                r.saw_video = true;
                r.used_video = true;
            } else if (m == SectionMatch::NoMatch && is_video_header(header_name(lx.text))) {
                r.saw_video = true;
            }
            section = m != SectionMatch::NoMatch && m != SectionMatch::Global;
            if (section) {
                header = i;
                match = m;
            }
            continue;
        }
        if (section && l.kind == LineKind::Assignment && l.key == id)
            r.last = InForce{.line = i, .header = header, .match = match};
    }
    return r;
}

[[nodiscard]] SettingSource::Kind source_kind(
    SectionMatch m,
    std::string_view name,
    const config_parser::PassNames& names
) noexcept {
    switch (m) {
        case SectionMatch::ExactCoreName: {
            if (infra::ieq(name, kGlobalSection))
                return SettingSource::Kind::Global;
            const auto own = [name](std::string_view row) {
                return infra::ieq(name, row);
            };
            if (std::ranges::any_of(names.core_sections, own))
                return SettingSource::Kind::LoadKind;
            return SettingSource::Kind::ExactCore;
        }
        case SectionMatch::PrefixWildcard:

            return name.rfind(kWildcard) == 0 ? SettingSource::Kind::AnyCore
                                              : SettingSource::Kind::PrefixWildcard;
        case SectionMatch::VideoQualified:
        case SectionMatch::VideoUnqualified:
            return SettingSource::Kind::VideoSection;
        case SectionMatch::Global:
        case SectionMatch::NoMatch:
            break;
    }
    return SettingSource::Kind::Default;
}

}

IniDocument::IniDocument(std::string text) : text_(std::move(text)) {}

IniDocument IniDocument::of(std::string_view bytes) {
    IniDocument doc{std::string{bytes}};
    const std::string_view text = doc.text_;
    bool seen_header = false;
    bool stopped = false;
    std::size_t at = 0;
    while (at < text.size()) {
        const std::size_t nl = text.find(kLineEnd, at);
        const std::size_t end = nl == std::string_view::npos ? text.size() : nl + 1;
        Line line{.at = at, .size = end - at, .kind = LineKind::Unknown};
        if (!stopped) {
            const std::string_view content = content_of(text, line);
            const Lexed lx = lex(content);
            stopped = lx.eof;
            const char first = lx.first();
            if (lx.text.empty()) {
                line.kind = commented(content) ? LineKind::Comment : LineKind::Blank;
            } else if (first == kSectionStart || first == kInclSection) {
                line.kind = first == kSectionStart ? LineKind::Header : LineKind::Include;
                seen_header = true;
            } else if (!seen_header) {
                line.kind = LineKind::BeforeFirst;
            } else if (const std::optional<KeyValue> kv = split(lx.text)) {
                if (const std::optional<SettingId> id = setting_named(kv->key)) {
                    line.kind = LineKind::Assignment;
                    line.key = *id;
                }
            }
        }
        doc.lines_.push_back(line);
        at = end;
    }
    return doc;
}

IniStamp IniDocument::stamp() const noexcept {
    return IniStamp::of(std::as_bytes(std::span<const char>(text_.data(), text_.size())));
}

std::expected<IniDocument, SettingVerdict> IniDocument::applied(const IniEdit& edit) const {
    using Kind = SettingEdit::Kind;
    if (!names_a_row(edit.id))
        return std::unexpected(SettingVerdict::RefusedRange);
    const std::string target = target_of(edit.scope);
    if (target.empty() || !scope_allowed(traits_of(edit.id).scopes, edit.scope.kind()))
        return std::unexpected(SettingVerdict::RefusedScope);

    const Kind kind = edit.edit.kind();
    const bool list = dialect_of(option_of(edit.id)).list;
    const bool entry_edit = kind == Kind::AddEntry || kind == Kind::RemoveEntry;
    if (kind == Kind::kCount || (kind != Kind::Remove && entry_edit != list))
        return std::unexpected(SettingVerdict::RefusedRange);

    Splice s;
    SettingValueText value{};
    if (const std::optional<SettingValue> v = edit.edit.value()) {
        const auto text = ini_value_text(edit.id, *v);
        if (!text)
            return std::unexpected(text.error());
        if (list && text->empty())
            return std::unexpected(SettingVerdict::RefusedRange);
        value = *text;
        s.new_line = spelled_key(edit.id);
        s.new_line += kAssign;
        s.new_line += value.view();
    }

    const Placement p = placement_of(text_, lines_, edit.id, target);

    const auto insert = [this, &s, &p, &edit] {
        if (p.anchor) {
            s.insert_after = p.anchor;
            return;
        }
        s.new_section = true;
        if (edit.scope.is_global())
            s.section_before = first_section_line(lines_);
    };
    switch (kind) {
        case Kind::Assign:
            if (p.keyed.empty()) {
                insert();
            } else {
                s.replace_at = p.keyed.back();
                s.replacement = with_value(text_, lines_[p.keyed.back()], value.view());
            }
            break;
        case Kind::Remove:
            s.deleted = p.keyed;
            break;
        case Kind::AddEntry:
            if (p.keyed.empty())
                insert();
            else
                s.insert_after = p.keyed.back();
            break;
        case Kind::RemoveEntry: {
            const std::size_t at = edit.edit.entry().value_or(SettingEdit::EntryIndex{}).row();
            if (at >= p.keyed.size())
                return std::unexpected(SettingVerdict::RefusedRange);
            s.deleted.push_back(p.keyed[at]);
            break;
        }
        case Kind::kCount:
            return std::unexpected(SettingVerdict::RefusedRange);
    }
    return IniDocument::of(spliced(text_, lines_, target, s));
}

IniDocument::Source IniDocument::source_of(
    SettingId id,
    const config_parser::PassNames& names
) const {
    if (!names_a_row(id))
        return Source{};
    const PassRead first = read_pass(text_, lines_, id, names);
    std::optional<InForce> found = first.last;
    config_parser::PassNames used = names;

    if (first.saw_video && !first.used_video) {
        config_parser::PassNames unqualified = names;
        unqualified.video_qualified = names.video_unqualified;
        const PassRead second = read_pass(text_, lines_, id, unqualified);
        if (second.last) {
            found = second.last;
            used = unqualified;
        }
    }
    if (!found)
        return Source{};
    const Line& h = lines_[found->header];
    const Lexed lx = lex(content_of(text_, h));
    const std::string_view name = header_name(lx.text);
    const auto [from, to] = raw_span(lx, 1, name.size());
    return Source{
        .kind = source_kind(found->match, name, used),
        .section = std::string_view{text_}.substr(h.at + from, to - from)
    };
}

std::vector<std::string_view> IniDocument::entries(SettingId id, const IniScope& scope) const {
    std::vector<std::string_view> out;
    const std::string target = target_of(scope);
    if (!names_a_row(id) || target.empty())
        return out;
    bool in = false;
    for (const Line& l : lines_) {
        if (l.kind == LineKind::Header) {
            in = infra::ieq(header_name(lex(content_of(text_, l)).text), target);
            continue;
        }
        if (!in || l.kind != LineKind::Assignment || l.key != id)
            continue;
        const auto [from, to] = value_span(lex(content_of(text_, l)));
        out.push_back(std::string_view{text_}.substr(l.at + from, to - from));
    }
    return out;
}

std::expected<SettingValueText, SettingVerdict> ini_value_text(
    SettingId id,
    const SettingValue& value
) {
    const auto refused = std::unexpected(SettingVerdict::RefusedRange);
    if (!names_a_row(id))
        return refused;
    const Option& o = option_of(id);
    const Dialect d = dialect_of(o);
    std::string text;
    if (const std::optional<SettingNumber> n = value.as_number()) {
        if (d.radix == Radix::Text || n->wide() < d.low || n->wide() > d.high)
            return refused;
        if (off_ladder(id, *n, d))
            return refused;
        text = format_number(n->wide(), d.radix);
    } else if (const std::optional<std::string_view> t = value.as_text()) {
        if (d.radix == Radix::Text) {
            if (t->size() > d.text_max || !reader_keeps(*t))
                return refused;
        } else {
            const std::optional<std::int64_t> parsed = number_in_text(*t, d.radix);
            if (!parsed || *parsed < d.low || *parsed > d.high || off_ladder(id, *parsed, d))
                return refused;
        }
        text = *t;
    } else {
        return refused;
    }

    if (o.name.size() + 1 + text.size() > kIniLineSize - 1)
        return refused;
    SettingValueText out;
    if (!out.assign(text))
        return refused;
    return out;
}

bool reads_alike(SettingId id, const ConfigValues& a, const ConfigValues& b) noexcept {
    if (!names_a_row(id))
        return true;
    const Option& o = option_of(id);
    const OptionCodec& codec = codec_for(o.type);
    const std::span<const std::byte> fa = infra::bytes_of(a).subspan(o.offset);
    const std::span<const std::byte> fb = infra::bytes_of(b).subspan(o.offset);
    switch (codec.shape) {
        case FieldShape::Scalar:
            return std::ranges::equal(fa.first(codec.width), fb.first(codec.width));
        case FieldShape::String: {
            const auto cap = static_cast<std::size_t>(o.shape.as_str().max);
            return infra::text_until_nul(fa.first(cap)) == infra::text_until_nul(fb.first(cap));
        }
        case FieldShape::StringSlots: {
            const OptionShape::StrArr& shape = o.shape.as_strarr();
            const auto item = static_cast<std::size_t>(shape.max);
            const auto slots = static_cast<std::size_t>(shape.slots);
            for (std::size_t n = 0; n < slots; ++n) {
                if (infra::text_until_nul(fa.subspan(n * item, item))
                    != infra::text_until_nul(fb.subspan(n * item, item)))
                    return false;
            }
            return true;
        }
        case FieldShape::CountedU32: {

            constexpr std::size_t kElement = sizeof(std::uint32_t);
            const std::size_t last = o.length / kElement - 1;
            const std::size_t na = std::min<std::size_t>(
                infra::load_native<std::uint32_t>(fa.first<kElement>()),
                last
            );
            const std::size_t nb = std::min<std::size_t>(
                infra::load_native<std::uint32_t>(fb.first<kElement>()),
                last
            );
            return na == nb
                && std::ranges::equal(
                       fa.subspan(kElement, na * kElement),
                       fb.subspan(kElement, nb * kElement)
                );
        }
        case FieldShape::Inert:
            break;
    }
    return true;
}

}
