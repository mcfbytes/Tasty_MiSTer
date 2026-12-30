// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config_parser.h"
#include "svc/config.h"
#include "infra/prelude.h"
#include "svc/config_field.h"
#include "svc/config_snapshot.h"
#include "svc/option_codec.h"
#include "config_detail.h"
#include "ini_lex.h"
#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "infra/tally.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <variant>

namespace mister::svc {

namespace {

using infra::icompare_n;
using infra::ieq;
using detail::RowId;
using detail::kExtSchema;
using detail::kSchema;

static_assert(std::size(kSchema) == kNumIniOptions, "req: ini_vars[] has exactly 111 entries");
static_assert(
    std::size(kExtSchema) == kNumExtOptions,
    "kNumExtOptions must count the tasty-only rows exactly"
);

consteval infra::Tally count_sentinels() {
    infra::Tally n{};
    for (const Option& o : kSchema) {
        if (o.sentinel_default)
            n.add();
    }
    return n;
}

static_assert(
    count_sentinels() == infra::Tally{3},
    "req: exactly three options have "
    "a compiled-in default outside [Int::min, Int::max]"
);

consteval bool shape_agrees_with_type(const Option& o) {
    switch (codec_for(o.type).shape) {
        case FieldShape::Scalar:
        case FieldShape::CountedU32:
            return std::holds_alternative<OptionShape::Int>(o.shape.value);
        case FieldShape::String:
            return std::holds_alternative<OptionShape::Str>(o.shape.value);
        case FieldShape::StringSlots:
            return std::holds_alternative<OptionShape::StrArr>(o.shape.value);
        case FieldShape::Inert:
            return false;
    }
    return false;
}

consteval bool rows_have_matching_shapes(std::span<const Option> rows) {
    for (const Option& o : rows) {
        if (!shape_agrees_with_type(o))
            return false;
    }
    return true;
}

static_assert(
    rows_have_matching_shapes(kSchema),
    "a schema row's OptionShape arm does not match its OptionType"
);
static_assert(
    rows_have_matching_shapes(kExtSchema),
    "an ext row's OptionShape arm does not match its OptionType"
);

consteval bool ext_rows_append_nothing() {
    for (const Option& o : kExtSchema) {
        const FieldShape shape = codec_for(o.type).shape;
        if (shape != FieldShape::Scalar && shape != FieldShape::String)
            return false;
    }
    return true;
}

static_assert(ext_rows_append_nothing(), "an ext row must be a scalar or one text, never an array");

[[nodiscard]] constexpr infra::ByteCount field_width(const FieldView& field) noexcept {
    if (std::holds_alternative<const std::uint8_t*>(field))
        return {sizeof(std::uint8_t)};
    if (std::holds_alternative<const bool*>(field))
        return {sizeof(bool)};
    if (std::holds_alternative<const std::uint16_t*>(field))
        return {sizeof(std::uint16_t)};
    if (std::holds_alternative<const std::int16_t*>(field))
        return {sizeof(std::int16_t)};
    if (std::holds_alternative<const std::int32_t*>(field))
        return {sizeof(std::int32_t)};
    if (std::holds_alternative<const std::uint32_t*>(field))
        return {sizeof(std::uint32_t)};
    if (std::holds_alternative<const float*>(field))
        return {sizeof(float)};
    return {};
}

[[nodiscard]] constexpr bool row_matches_field(const Option& o, const FieldView& field) {
    const OptionCodec& codec = codec_for(o.type);
    switch (codec.shape) {
        case FieldShape::Scalar:
            return field_width(field) == infra::ByteCount{codec.width};
        case FieldShape::String: {
            const auto* text = std::get_if<std::span<const char>>(&field);
            return text != nullptr
                && text->size() == o.length
                && static_cast<std::size_t>(o.shape.as_str().max) <= text->size();
        }
        case FieldShape::StringSlots: {
            const auto* slots = std::get_if<std::span<const char[256]>>(&field);
            if (slots == nullptr)
                return false;
            const OptionShape::StrArr& shape = o.shape.as_strarr();
            return static_cast<std::size_t>(shape.slots) == slots->size()
                && static_cast<std::size_t>(shape.max) == sizeof((*slots)[0])
                && slots->size_bytes() == o.length;
        }
        case FieldShape::CountedU32: {
            const auto* list = std::get_if<std::span<const std::uint32_t, 256>>(&field);
            return list != nullptr && list->size_bytes() == o.length;
        }
        case FieldShape::Inert:
            return false;
    }
    return false;
}

consteval bool rows_match_fields() {
    const ConfigValues d{};
    return detail::every_row([&d](RowId row) {
        return row_matches_field(
            detail::option_at(row),
            detail::field_of(d, detail::setting_of(row))
        );
    });
}

static_assert(rows_match_fields(), "a schema row and its field disagree in form or size");

[[nodiscard]] constexpr const void* address_of(const FieldView& field) noexcept {
    if (const auto* p = std::get_if<const std::uint8_t*>(&field))
        return *p;
    if (const auto* p = std::get_if<const bool*>(&field))
        return *p;
    if (const auto* p = std::get_if<const std::uint16_t*>(&field))
        return *p;
    if (const auto* p = std::get_if<const std::int16_t*>(&field))
        return *p;
    if (const auto* p = std::get_if<const std::int32_t*>(&field))
        return *p;
    if (const auto* p = std::get_if<const std::uint32_t*>(&field))
        return *p;
    if (const auto* p = std::get_if<const float*>(&field))
        return *p;
    if (const auto* s = std::get_if<std::span<const char>>(&field))
        return s->data();
    if (const auto* s = std::get_if<std::span<const char[256]>>(&field))
        return s->data();
    if (const auto* s = std::get_if<std::span<const std::uint32_t, 256>>(&field))
        return s->data();
    return nullptr;
}

consteval bool fields_are_distinct() {
    const ConfigValues d{};
    std::array<const void*, kNumIniOptions + kNumExtOptions> at{};
    std::size_t n = 0;
    (void)detail::every_row([&](RowId row) {
        at[n++] = address_of(detail::field_of(d, detail::setting_of(row)));
        return true;
    });
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            if (at[i] == at[j])
                return false;
        }
    }
    return n == at.size();
}

static_assert(fields_are_distinct(), "two schema rows name one field");

consteval bool ext_names_are_new() {
    for (const Option& e : kExtSchema) {
        for (const Option& o : kSchema) {
            if (ieq(e.name, o.name))
                return false;
        }
    }
    return true;
}

static_assert(ext_names_are_new(), "an ext row reuses a classic option name");

constexpr char kSectionStart = '[';
constexpr char kSectionEnd = ']';
constexpr char kInclSection = '+';

void record(ParseLog& log, ParseError::Kind kind, std::string_view name, std::string_view value) {

    if (log.count >= kMaxParseErrors)
        return;
    const std::string_view words = wording_for(kind);
    ParseError& slot = log.errors[log.count];
    slot.kind = kind;
    FixedStr<kParseErrorChars, StrFit::Clip> msg;
    (void)msg.append(name);
    (void)msg.append(": ");
    if (words.front() == '\'') {
        (void)msg.append("'");
        (void)msg.append(value);
    }
    (void)msg.append(words);
    slot.text = msg;
    ++log.count;
}

void record_unknown(ParseLog& log, std::string_view key) {
    record(log, ParseError::Kind::UnknownOption, key, {});
}

void record_diag(
    ParseLog& log,
    const Option& o,
    std::string_view text,
    std::optional<ParseError::Kind> kind
) {
    if (kind)
        record(log, *kind, o.name, text);
}

void assign_number(const Option& o, std::string_view text, ConfigField out, ParseLog& log) {
    const ParsedValue v = codec_for(o.type).parse(o, text);
    record_diag(log, o, text, v.error);
    out.store(v.bits);
}

struct SectionVerdict {
    SectionMatch kind = SectionMatch::NoMatch;
    bool matched = false;
    bool video_header = false;
};

SectionVerdict classify_section(std::string_view raw, const config_parser::PassNames& names) {
    SectionVerdict v;
    if (raw.empty())
        return v;
    const char lead = raw.front();
    if (lead != kSectionStart && lead != kInclSection)
        return v;

    const std::string_view body = raw.substr(1);
    std::size_t end = body.size();
    std::size_t wc_pos = std::string_view::npos;
    std::size_t eq_pos = std::string_view::npos;
    for (std::size_t i = 0; i < body.size(); ++i) {
        const char ch = body[i];
        if (ch == kSectionEnd) {
            end = i;
            break;
        }
        if (ch == '*')
            wc_pos = i;
        if (ch == '=')
            eq_pos = i;
    }
    const std::string_view name = body.substr(0, end);

    const std::string_view cur = names.core_name;
    const std::string_view orig = names.orig_core_name.empty() ? names.core_name
                                                               : names.orig_core_name;

    if (ieq(name, "MiSTer")) {
        v.kind = SectionMatch::ExactCoreName;
        v.matched = true;
        return v;
    }
    for (const std::string_view own : names.core_sections) {
        if (!ieq(name, own))
            continue;
        v.kind = SectionMatch::ExactCoreName;
        v.matched = true;
        return v;
    }

    const bool wildcard = (wc_pos != std::string_view::npos);
    const bool hit = wildcard ? (icompare_n(name, orig, infra::ByteCount{wc_pos}) == 0
                                 || icompare_n(name, cur, infra::ByteCount{wc_pos}) == 0)
                              : (ieq(name, orig) || ieq(name, cur));
    if (hit) {
        v.kind = wildcard ? SectionMatch::PrefixWildcard : SectionMatch::ExactCoreName;
        v.matched = true;
        return v;
    }

    if (eq_pos != std::string_view::npos
        && icompare_n(name, "video", infra::ByteCount{eq_pos}) == 0) {
        v.video_header = true;
        const std::string_view mode = name.substr(eq_pos + 1);
        if (ieq(mode, names.video_qualified)) {

            v.kind = (names.video_qualified == names.video_unqualified)
                ? SectionMatch::VideoUnqualified
                : SectionMatch::VideoQualified;
            v.matched = true;
        }
    }
    return v;
}

class IniLineReader {
public:
    explicit IniLineReader(std::string_view text) : text_(text) {
        line_.reserve(ini_lex::kIniLineSize);
    }

    struct Line {
        std::string_view text;
        bool eof = false;
    };

    [[nodiscard]] Line next() {
        line_.clear();
        const ini_lex::KeptLine k = ini_lex::keep_line(text_, pos_, [this](char c, std::size_t) {
            line_.push_back(c);
        });
        line_.resize(k.kept);
        pos_ = k.next;
        return Line{line_, k.stop != ini_lex::LineStop::Newline};
    }

private:
    std::string_view text_;
    std::size_t pos_ = 0;
    std::string line_;
};

char char_at(std::string_view s, std::size_t i) {
    return i < s.size() ? s[i] : '\0';
}

void parse_var(
    std::string_view line,
    ConfigValues& into,
    ParseLog& log,
    detail::ArrayAppendSeen& array_append
) {

    std::size_t i = 0;
    for (;;) {
        const char ch = char_at(line, i);
        if (ch == '=' || infra::ascii_blank(ch))
            break;

        if (ch == '\0')
            return;
        ++i;
    }
    const std::string_view key{line.data(), i};

    ++i;
    while (char_at(line, i) == '=' || infra::ascii_blank(char_at(line, i)))
        ++i;

    const std::string_view text = line.substr(i);

    std::optional<RowId> found;
    for (std::size_t j = 0; j < std::size(kSchema); ++j) {
        if (ieq(key, kSchema[j].name))
            found = RowId::classic(j);
    }

    for (std::size_t j = 0; !found && j < std::size(kExtSchema); ++j) {
        if (ieq(key, kExtSchema[j].name)) {
            found = RowId::extension(j);
        }
    }
    if (!found) {
        record_unknown(log, key);
        return;
    }

    const RowId var_id = *found;
    const Option& o = detail::option_at(var_id);
    ConfigField field{into, detail::setting_of(var_id)};

    switch (codec_for(o.type).shape) {
        case FieldShape::String:
            field.assign_string(text);
            break;
        case FieldShape::StringSlots:

            if (!array_append[var_id]) {
                array_append[var_id] = true;
                field.clear_slots();
            }
            field.fill_first_empty_slot(text);
            break;
        case FieldShape::CountedU32: {

            if (!array_append[var_id]) {
                array_append[var_id] = true;
                field.clear_count();
            }
            if (std::optional<ConfigField> element = field.next_element())
                assign_number(o, text, *element, log);
            break;
        }
        case FieldShape::Scalar:

            assign_number(o, text, field, log);
            break;
        case FieldShape::Inert:
            break;
    }
}

}

SectionMatch config_parser::match_section(std::string_view header, const PassNames& names) {
    if (header.empty())
        return SectionMatch::Global;
    return classify_section(header, names).kind;
}

config_parser::PassOutcome config_parser::parse(
    std::string_view text,
    const PassNames& names,
    ConfigBuilder& builder,
    ParseLog& log
) {
    ConfigValues& into = builder.values();

    PassOutcome outcome;

    bool section = false;

    detail::ArrayAppendSeen array_append{};

    const auto enter_section = [&](std::string_view header) {
        const SectionVerdict v = classify_section(header, names);
        if (v.video_header)
            outcome.saw_video_section = true;
        if (v.kind == SectionMatch::VideoQualified || v.kind == SectionMatch::VideoUnqualified) {
            outcome.used_video_section = true;
        }
        section = v.matched;
        if (section) {
            for (bool& a : array_append)
                a = false;
        }
    };

    IniLineReader reader{text};

    for (;;) {
        const auto [line, eof] = reader.next();
        const char first = line.empty() ? '\0' : line.front();

        if (first == kSectionStart) {
            enter_section(line);
        } else if (first == kInclSection && !section) {
            enter_section(line);
        } else if (section) {
            parse_var(line, into, log, array_append);
        }

        if (eof)
            break;
    }
    return outcome;
}

ParseLog config_parser::parse_two_pass(
    std::string_view text,
    const PassNames& names,
    ConfigBuilder& into
) {
    ParseLog log;

    const PassOutcome p1 = parse(text, names, into, log);

    if (p1.saw_video_section && !p1.used_video_section) {
        PassNames unqualified = names;
        unqualified.video_qualified = names.video_unqualified;
        parse(text, unqualified, into, log);
        into.values().second_pass_ran = true;
    }
    return log;
}

}
