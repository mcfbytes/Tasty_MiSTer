// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/ini_findings.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "svc/config.h"
#include "svc/config/ini_header_text.h"
#include "svc/config/setting_traits.h"
#include "svc/config_parser.h"

namespace mister::svc {
namespace {

using LineKind = IniDocument::LineKind;

constexpr char kCommentChar = ';';
constexpr char kLineEnd = '\n';
constexpr char kSectionEnd = ']';
constexpr char kWildcard = '*';
constexpr std::string_view kGlobalSection = "MiSTer";

[[nodiscard]] constexpr bool is_blank(char c) noexcept {
    return c == ' ' || c == '\t';
}

[[nodiscard]] bool every_core(std::string_view name) noexcept {
    return name.rfind(kWildcard) == 0;
}

[[nodiscard]] bool repeatable(SettingId id) noexcept {
    return traits_of(id).shape == ValueShape::List;
}

}

IniHeaderText IniHeaderText::of(std::string_view bytes) noexcept {
    std::array<char, kKeptMax> line{};
    std::size_t n = 0;
    bool ignore = false;
    bool skip = true;
    for (const char c : bytes) {
        if (c == '\0' || c == kLineEnd)
            break;
        if (!is_blank(c))
            skip = false;
        if (n >= kKeptMax || c == kCommentChar)
            ignore = true;
        if (config_parser::admits(c) && !ignore && !skip)
            line[n++] = c;
    }
    while (n > 0 && is_blank(line[n - 1]))
        --n;
    IniHeaderText out;
    (void)out.text_.assign(std::string_view{line.data(), n});
    return out;
}

std::string_view IniHeaderText::name() const& noexcept {
    if (text_.empty())
        return {};
    const std::string_view body = kept().substr(1);
    return body.substr(0, body.find(kSectionEnd));
}

IniFindings ini_findings(const IniDocument& doc) {
    IniFindings out;
    IniCoreName section;
    bool in_global = false;
    bool in_every_core = false;
    std::array<bool, kSettingCount> set_in_global{};
    const auto add = [&out, &section](IniFinding::Kind kind, IniLineNo line, SettingId key) {
        const auto empty = std::ranges::find(out.rows, IniFinding::Kind::kCount, &IniFinding::kind);
        if (empty == out.rows.end()) {
            if (out.dropped < std::numeric_limits<std::uint8_t>::max())
                ++out.dropped;
            return;
        }
        *empty = IniFinding{.kind = kind, .line = line, .key = key, .section = section};
    };
    bool seen_section = false;
    for (std::size_t i = 0; i < doc.lines().size(); ++i) {
        const IniDocument::Line& l = doc.lines()[i];
        const IniLineNo line = IniLineNo::of_index(i).value_or(IniLineNo{});
        const std::string_view bytes = doc.text().substr(l.at, l.size);

        if (l.kind == LineKind::Header || (l.kind == LineKind::Include && !seen_section)) {
            const IniHeaderText header = IniHeaderText::of(bytes);
            const std::string_view name = header.name();
            seen_section = true;
            section = IniCoreName{};
            (void)section.assign(name);
            in_global = infra::ieq(name, kGlobalSection);
            in_every_core = !in_global && every_core(name);
            continue;
        }
        if (l.kind == LineKind::BeforeFirst) {
            add(IniFinding::Kind::BeforeFirstSection, line, SettingId::kCount);
            continue;
        }
        if (l.kind != LineKind::Assignment)
            continue;
        const ScopeRule scopes = traits_of(l.key).scopes;
        const bool out_of_place = (scopes == ScopeRule::GlobalOnly && !in_global)
            || (scopes == ScopeRule::CoreSectionsOnly && in_global);
        if (out_of_place) {
            add(IniFinding::Kind::OutOfPlace, line, l.key);
            continue;
        }
        if (repeatable(l.key))
            continue;
        bool& seen = set_in_global[infra::ordinal(l.key)];
        if (in_every_core) {
            if (seen)
                add(IniFinding::Kind::ShadowsGlobal, line, l.key);
            continue;
        }
        if (!in_global)
            continue;
        if (seen)
            add(IniFinding::Kind::RepeatedInGlobal, line, l.key);
        seen = true;
    }
    return out;
}

}
