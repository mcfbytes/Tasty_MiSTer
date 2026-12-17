// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/doc_text.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <optional>
#include <utility>

#include "infra/ascii.h"
#include "infra/span_cut.h"
#include "infra/utf8.h"

namespace mister::ui {
namespace {

using Line = DocText::Line;
using LineKind = DocText::LineKind;

struct TabStop {
    std::size_t v = 0;

    [[nodiscard]] constexpr bool reached(std::size_t column) const noexcept {
        return column % v == 0;
    }
};

constexpr TabStop kTabStop{4};

struct RuleMarks {
    std::size_t v = 0;

    [[nodiscard]] constexpr bool met_by(std::size_t marks) const noexcept { return marks >= v; }
};

constexpr RuleMarks kRuleMarks{3};

struct HeadingLevel {
    std::size_t v = 0;

    [[nodiscard]] static constexpr std::optional<HeadingLevel> of(std::string_view s) noexcept {
        constexpr std::size_t kDeepest = 6;
        std::size_t n = 0;
        while (n < s.size() && s[n] == '#')
            ++n;
        if (n == 0 || n > kDeepest)
            return std::nullopt;
        if (n < s.size() && s[n] != ' ')
            return std::nullopt;
        return HeadingLevel{n};
    }

    [[nodiscard]] constexpr std::string_view title_of(std::string_view s) const noexcept {
        return s.substr(v);
    }
};

struct Indent {
    std::string_view lead;
    std::string_view hang;
};

constexpr Indent kBulletIndent{.lead = "- ", .hang = "  "};
constexpr std::string_view kFences[] = {"```", "~~~"};
constexpr std::string_view kBulletMarks = "-*+";
constexpr std::string_view kRuleChars = "-*_";
constexpr std::string_view kAutolinkScheme = "http";

std::string expand_tabs(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (const char c : raw) {
        if (c != '\t') {
            out.push_back(c);
            continue;
        }
        do {
            out.push_back(' ');
        } while (!kTabStop.reached(out.size()));
    }
    return out;
}

bool rule_line(std::string_view s) noexcept {
    const std::string_view body = infra::trim_end_matches(infra::trim_start_matches(s, " "), " ");
    if (body.empty() || kRuleChars.find(body.front()) == std::string_view::npos)
        return false;
    std::size_t marks = 0;
    for (const char c : body) {
        if (c == body.front()) {
            ++marks;
        } else if (c != ' ') {
            return false;
        }
    }
    return kRuleMarks.met_by(marks);
}

std::string plain_words(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    std::size_t i = 0;
    while (i < s.size()) {
        const char c = s[i];
        const bool has_next = i + 1 < s.size();
        if (c == '\\' && has_next) {
            ++i;
            out.push_back(s[i]);
            ++i;
            continue;
        }
        if (c == '!' && has_next && s[i + 1] == '[') {
            ++i;
            continue;
        }
        if (c == '[') {
            const std::size_t close = s.find(']', i + 1);
            const bool target = close != std::string_view::npos
                && close + 1 < s.size()
                && (s[close + 1] == '(' || s[close + 1] == '[');
            if (target) {
                const char ender = s[close + 1] == '(' ? ')' : ']';
                const std::size_t end = s.find(ender, close + 1);
                if (end != std::string_view::npos) {
                    out.append(plain_words(s.substr(i + 1, close - i - 1)));
                    i = end + 1;
                    continue;
                }
            }
        }
        if (c == '<' && s.substr(i + 1).starts_with(kAutolinkScheme)) {
            const std::size_t end = s.find('>', i + 1);
            if (end != std::string_view::npos) {
                out.append(s.substr(i + 1, end - i - 1));
                i = end + 1;
                continue;
            }
        }
        if (c == '*' || c == '`') {
            ++i;
            continue;
        }

        if (c == '_') {
            const bool inner = i > 0
                && has_next
                && infra::ascii_alnum(s[i - 1])
                && infra::ascii_alnum(s[i + 1]);
            if (!inner) {
                ++i;
                continue;
            }
        }
        out.push_back(c);
        ++i;
    }
    return out;
}

bool fence(std::string_view s) noexcept {
    return std::ranges::any_of(kFences, [s](std::string_view f) { return s.starts_with(f); });
}

class LineLayout {
public:
    explicit LineLayout(bool in_code) noexcept : code_(in_code) {}

    void lay(std::string_view raw, DocText::Format format);

    [[nodiscard]] bool in_code() const noexcept { return code_; }

    [[nodiscard]] RowCount count() const noexcept { return RowCount::truncating(lines_.size()); }

    [[nodiscard]] std::vector<Line> take() && { return std::move(lines_); }

private:
    void wrap(std::string_view text, LineKind kind, Indent indent);
    void plain(std::string_view raw);
    void markdown(std::string_view raw);

    bool code_;
    std::vector<Line> lines_;
};

void LineLayout::wrap(std::string_view text, LineKind kind, Indent indent) {
    std::string_view rest = infra::trim_end_matches(text, " ");
    bool first = true;
    while (!rest.empty()) {
        const std::string_view prefix = first ? indent.lead : indent.hang;
        first = false;
        const infra::ByteCount room = DocText::kWrapBytes - infra::ByteCount::of(prefix.size());
        if (infra::ByteCount::of(rest.size()) <= room) {
            lines_.push_back(Line{.kind = kind, .text = std::string{prefix}.append(rest)});
            return;
        }

        const std::string_view over = infra::affine::first(rest, room + infra::ByteCount{1});
        const std::size_t space = over.rfind(' ');
        std::string_view piece;
        if (space != std::string_view::npos && space > 0) {
            piece = infra::trim_end_matches(rest.substr(0, space), " ");
            rest = infra::trim_start_matches(rest.substr(space), " ");
        } else {
            const std::string_view fits = over.substr(0, over.size() - 1);
            piece = infra::utf8_prefix(over, fits.size());
            if (piece.empty())
                piece = fits;
            rest.remove_prefix(piece.size());
        }
        if (!piece.empty())
            lines_.push_back(Line{.kind = kind, .text = std::string{prefix}.append(piece)});
    }
}

void LineLayout::plain(std::string_view raw) {
    const std::string body = expand_tabs(raw);
    if (infra::trim_end_matches(body, " ").empty()) {
        lines_.push_back(Line{.kind = LineKind::Blank, .text = {}});
        return;
    }
    wrap(body, LineKind::Text, Indent{});
}

void LineLayout::markdown(std::string_view raw) {
    const std::string body = expand_tabs(raw);
    const std::string_view line = infra::trim_start_matches(body, " ");
    if (fence(line)) {
        code_ = !code_;
        return;
    }
    if (code_) {
        lines_.push_back(
            Line{.kind = LineKind::Code, .text = std::string{infra::trim_end_matches(body, " ")}}
        );
        return;
    }
    if (infra::trim_end_matches(line, " ").empty() || rule_line(line)) {
        lines_.push_back(Line{.kind = LineKind::Blank, .text = {}});
        return;
    }
    if (const std::optional<HeadingLevel> level = HeadingLevel::of(line)) {
        std::string_view title = infra::trim_end_matches(level->title_of(line), " ");
        while (!title.empty() && title.back() == '#')
            title.remove_suffix(1);
        wrap(plain_words(infra::trim_start_matches(title, " ")), LineKind::Heading, Indent{});
        return;
    }
    const bool bullet = line.size() > 1
        && kBulletMarks.find(line.front()) != std::string_view::npos
        && line[1] == ' ';
    if (bullet) {
        wrap(
            plain_words(infra::trim_start_matches(line.substr(1), " ")),
            LineKind::Bullet,
            kBulletIndent
        );
        return;
    }
    std::string_view quoted = line;
    if (quoted.front() == '>')
        quoted = infra::trim_start_matches(quoted.substr(1), " ");
    wrap(plain_words(quoted), LineKind::Text, Indent{});
}

void LineLayout::lay(std::string_view raw, DocText::Format format) {
    if (!raw.empty() && raw.back() == '\r')
        raw.remove_suffix(1);
    switch (format) {
        case DocText::Format::Plain:
            plain(raw);
            break;
        case DocText::Format::Markdown:
            markdown(raw);
            break;
    }
}

std::string_view shorter_head(std::string_view raw, infra::ByteCount want) noexcept {
    const infra::ByteCount cap = std::min(want, infra::ByteCount::of(raw.size() - 1));
    const std::string_view head = infra::affine::first(raw, cap);
    if (const std::size_t space = head.rfind(' '); space != std::string_view::npos && space > 0)
        return head.substr(0, space + 1);
    const std::string_view whole = cap.utf8_head_of(raw);
    return whole.empty() ? raw.substr(0, raw.size() - 1) : whole;
}

}

DocText::Format DocText::format_of(std::string_view rel) noexcept {
    return infra::iends_with(rel, ".md") || infra::iends_with(rel, ".markdown") ? Format::Markdown
                                                                                : Format::Plain;
}

std::vector<DocText::Line> DocText::lay_out(std::string_view bytes, Format format, bool ends) {
    return lay_out_page(
               bytes,
               format,
               ends,
               RowCount::truncating(std::numeric_limits<std::uint32_t>::max())
    )
        .lines;
}

DocText::Page DocText::lay_out_page(
    std::string_view bytes,
    Format format,
    bool ends,
    RowCount max_lines
) {
    const RowCount budget = std::max(max_lines, kOneRow);
    const std::string_view text = infra::affine::first(bytes, consumed(bytes, ends));
    Page page{};
    bool code = false;
    std::size_t at = 0;
    while (at < text.size()) {
        const std::size_t nl = text.find('\n', at);
        const std::size_t end = nl == std::string_view::npos ? text.size() : nl + 1;
        std::string_view raw = text.substr(at, (nl == std::string_view::npos ? end : nl) - at);
        LineLayout laid{code};
        laid.lay(raw, format);
        const RowCount room = budget - RowCount::truncating(page.lines.size());
        if (laid.count() > room && !page.lines.empty())
            break;
        std::size_t taken_to = end;
        while (laid.count() > room && !raw.empty()) {
            raw = shorter_head(raw, room.share_of(infra::ByteCount::of(raw.size()), laid.count()));
            laid = LineLayout{code};
            laid.lay(raw, format);
            taken_to = at + raw.size();
        }
        code = laid.in_code();
        std::ranges::move(std::move(laid).take(), std::back_inserter(page.lines));
        at = taken_to;
        if (taken_to != end)
            break;
    }
    page.taken = text.substr(0, at);
    return page;
}

infra::ByteCount DocText::consumed(std::string_view bytes, bool ends) noexcept {
    if (ends || bytes.empty())
        return infra::ByteCount::of(bytes.size());
    if (const std::size_t nl = bytes.rfind('\n'); nl != std::string_view::npos)
        return infra::ByteCount::of(nl + 1);
    if (const std::size_t space = bytes.rfind(' '); space != std::string_view::npos && space > 0)
        return infra::ByteCount::of(space + 1);
    const std::size_t cut = infra::utf8_prefix(bytes, bytes.size() - 1).size();
    return infra::ByteCount::of(cut == 0 ? bytes.size() : cut);
}

}
