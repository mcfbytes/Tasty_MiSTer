// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/ini_rescue_edit.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "infra/message_sum.h"
#include "svc/config/ini_findings.h"
#include "svc/config/ini_header_text.h"
#include "svc/config/setting_traits.h"
#include "svc/config_parser.h"

namespace mister::svc {
namespace {

using LineKind = IniDocument::LineKind;

constexpr std::string_view kGlobalSection = "MiSTer";
constexpr std::string_view kVideoSection = "video";
constexpr char kAssign = '=';
constexpr char kLineEnd = '\n';
constexpr std::string_view kDirectVideoOff = "0";

struct KeySet {
    std::array<bool, kSettingCount> in{};

    [[nodiscard]] bool has(SettingId id) const noexcept { return in[infra::ordinal(id)]; }
};

[[nodiscard]] KeySet keys_of(const IniRescueEdit& edit) noexcept {
    KeySet k;
    for (const SafeAssignment& a : kSafePicture)
        k.in[infra::ordinal(a.id)] = true;
    if (!edit.analog.none()) {
        k.in[infra::ordinal(SettingId::ForcedScandoubler)] = true;
        k.in[infra::ordinal(SettingId::CompositeSync)] = true;
    }
    if (edit.direct_video_off)
        k.in[infra::ordinal(SettingId::DirectVideo)] = true;
    return k;
}

struct Row {
    SettingId id = SettingId::kCount;
    std::string_view text{};
};

template <class Fn>
void for_each_row(const IniRescueEdit& edit, Fn&& fn) {
    for (const SafeAssignment& a : kSafePicture)
        fn(Row{a.id, a.text});
    if (edit.direct_video_off)
        fn(Row{SettingId::DirectVideo, kDirectVideoOff});
    if (edit.analog.none())
        return;
    const SafeAnalogSet& set = edit.analog.analog_set();
    fn(Row{SettingId::ForcedScandoubler, set.forced_scandoubler});
    fn(Row{SettingId::CompositeSync, set.composite_sync});
}

[[nodiscard]] bool is_video_header(std::string_view name) noexcept {
    const std::size_t eq = name.rfind(kAssign);
    return eq != std::string_view::npos
        && infra::icompare_n(name, kVideoSection, infra::ByteCount{eq}) == 0;
}

struct Stripped {
    std::string text;
    bool saw_video = false;
    bool used_video = false;
};

[[nodiscard]] Stripped stripped(
    const IniDocument& doc,
    const config_parser::PassNames& names,
    const KeySet& keys
) {
    Stripped out;
    out.text.reserve(doc.text().size());
    bool active = false;
    bool global = false;
    for (const IniDocument::Line& l : doc.lines()) {
        const std::string_view bytes = doc.text().substr(l.at, l.size);

        if (l.kind == LineKind::Header || (l.kind == LineKind::Include && !active)) {
            const IniHeaderText h = IniHeaderText::of(bytes);
            const SectionMatch m = config_parser::match_section(h.kept(), names);
            if (m == SectionMatch::VideoQualified || m == SectionMatch::VideoUnqualified) {
                out.saw_video = true;
                out.used_video = true;
            } else if (m == SectionMatch::NoMatch && is_video_header(h.name())) {
                out.saw_video = true;
            }
            active = m != SectionMatch::NoMatch && m != SectionMatch::Global;
            global = active && infra::ieq(h.name(), kGlobalSection);
        } else if (active && !global && l.kind == LineKind::Assignment && keys.has(l.key)) {
            continue;
        }
        out.text += bytes;
    }
    return out;
}

[[nodiscard]] std::expected<IniDocument, SettingVerdict> with_row(IniDocument doc, const Row& row) {
    IniEdit e{.id = row.id, .scope = IniScope::global()};
    if (!row.text.empty()) {
        const std::optional<SettingValue> v = SettingValue::text(row.text);
        if (!v)
            return std::unexpected(SettingVerdict::RefusedRange);
        e.edit = SettingEdit::assign(*v);
    }
    auto r = doc.applied(e);
    if (r)
        return std::move(*r);
    if (r.error() == SettingVerdict::Unchanged)
        return doc;
    return r;
}

[[nodiscard]] std::string safe_text(const IniRescueEdit& edit) {
    std::string out;
    out += '[';
    out += kGlobalSection;
    out += ']';
    out += kLineEnd;
    for_each_row(edit, [&out](const Row& row) {
        if (row.text.empty())
            return;
        out += traits_of(row.id).ini_key;
        out += kAssign;
        out += row.text;
        out += kLineEnd;
    });
    return out;
}

struct Refresh {
    const IniDocument& before;
    const IniDocument& after;
};

[[nodiscard]] bool reads_back(
    const Refresh& file,
    const IniRescueEdit& edit,
    const KeySet& keys,
    const config_parser::PassNames& names
) {
    ConfigBuilder was{};
    ConfigBuilder now{};
    ConfigBuilder want{};
    (void)config_parser::parse_two_pass(file.before.text(), names, was);
    (void)config_parser::parse_two_pass(file.after.text(), names, now);
    (void)config_parser::parse_two_pass(safe_text(edit), names, want);
    for (const SettingTraits& t : kSettingTraits) {
        const ConfigValues& expected = keys.has(t.id) ? want.values() : was.values();
        if (!reads_alike(t.id, now.values(), expected))
            return false;
    }
    return true;
}

}

std::expected<IniDocument, SettingVerdict> rescued(
    const IniDocument& doc,
    const IniRescueEdit& edit,
    const config_parser::PassNames& names
) {
    const KeySet keys = keys_of(edit);
    Stripped first = stripped(doc, names, keys);
    IniDocument cur = IniDocument::of(first.text);

    if (first.saw_video && !first.used_video) {
        config_parser::PassNames unqualified = names;
        unqualified.video_qualified = names.video_unqualified;
        cur = IniDocument::of(stripped(cur, unqualified, keys).text);
    }
    std::expected<IniDocument, SettingVerdict> result = std::move(cur);
    for_each_row(edit, [&result](const Row& row) {
        if (result)
            result = with_row(std::move(*result), row);
    });
    if (!result)
        return result;
    if (!reads_back(Refresh{.before = doc, .after = *result}, edit, keys, names))
        return std::unexpected(SettingVerdict::RefusedVerify);
    return result;
}

}
