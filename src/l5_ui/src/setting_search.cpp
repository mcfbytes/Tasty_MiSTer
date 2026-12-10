// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/setting_search.h"

#include <algorithm>
#include <array>
#include <compare>
#include <optional>

#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "svc/config/setting_traits.h"
#include "ui/settings/front_end_bg_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_words.h"

namespace mister::ui {
namespace {

using Field = SettingSearch::Field;
using Hit = SettingSearch::Hit;

constexpr std::string_view kBackgroundHelp = "Picks the picture behind the menu on the front end.";
constexpr std::string_view kBackgroundWords = "wallpaper backdrop bars spectrum black f1";
constexpr std::string_view kPathJoin = " > ";

struct Candidate {
    Hit hit{};
    std::string_view label{};

    friend std::weak_ordering operator<=>(const Candidate& a, const Candidate& b) noexcept {
        if (a.hit.field != b.hit.field)
            return a.hit.field <=> b.hit.field;
        const std::weak_ordering order = infra::icompare(a.label, b.label);
        if (order != std::weak_ordering::equivalent)
            return order;
        return a.hit.id <=> b.hit.id;
    }

    friend bool operator==(const Candidate& a, const Candidate& b) noexcept {
        return (a <=> b) == std::weak_ordering::equivalent;
    }
};

std::string_view trimmed(std::string_view text) noexcept {
    while (!text.empty() && infra::ascii_space(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && infra::ascii_space(text.back()))
        text.remove_suffix(1);
    return text;
}

struct Words {
    std::string_view label{};
    std::string_view ini_key{};
    std::string_view synonyms{};
    std::string_view help{};
};

struct Query {
    std::string_view text{};
    std::string_view spelled{};
};

std::optional<Field> best_field(const Words& words, const Query& query) noexcept {
    const std::string_view text = query.text;
    const std::string_view spelled = query.spelled;
    if (infra::istarts_with(words.label, text))
        return Field::LabelStart;
    if (infra::icontains(words.label, text))
        return Field::Label;
    if (!words.ini_key.empty()
        && (infra::icontains(words.ini_key, text) || infra::icontains(words.ini_key, spelled)))
        return Field::IniKey;
    if (infra::icontains(words.synonyms, text))
        return Field::Synonym;
    if (infra::icontains(words.help, text))
        return Field::Help;
    return std::nullopt;
}

bool reachable(svc::SettingId id) noexcept {
    const svc::SettingId home = setting_home_of(id);
    return home != svc::SettingId::kCount && setting_group_of(home).has_value();
}

std::optional<SettingGroup> group_of_status(StatusSetting status) noexcept {
    for (const SettingLayoutRow& r : kSettingLayout)
        if (r.kind == SettingLayoutRow::Kind::Status && r.status == status)
            return r.group;
    return std::nullopt;
}

std::string path_of_group(SettingGroup group) {
    std::array<std::string_view, infra::ordinal(SettingGroup::kCount)> titles{};
    std::size_t depth = 0;
    for (SettingGroup at = group; at != SettingGroup::Hub && at != SettingGroup::kCount;
         at = group_info(at).parent) {
        if (depth == titles.size())
            break;
        titles[depth++] = group_info(at).title;
    }
    std::string path;
    while (depth != 0) {
        path += titles[--depth];
        if (depth != 0)
            path += kPathJoin;
    }
    return path;
}

}

std::vector<SettingSearch::Hit> SettingSearch::matching(std::string_view text) {
    TASTY_SEAT_BODY(SettingSearch);
    text = trimmed(text);
    if (too_short(text))
        return {};
    std::string spelled{text};
    std::ranges::replace(spelled, ' ', '_');
    const Query query{.text = text, .spelled = spelled};

    std::vector<Candidate> found;
    for (const SettingWords& w : kSettingWords) {
        if (!reachable(w.id))
            continue;
        const Words words{
            .label = w.label,
            .ini_key = svc::traits_of(w.id).ini_key,
            .synonyms = w.synonyms,
            .help = w.help
        };
        if (const std::optional<Field> field = best_field(words, query))
            found.push_back(Candidate{.hit = Hit{.id = w.id, .field = *field}, .label = w.label});
    }
    if (group_of_status(StatusSetting::FrontEndBackground)) {
        const Words words{
            .label = kFrontEndBgTitle,
            .synonyms = kBackgroundWords,
            .help = kBackgroundHelp
        };
        if (const std::optional<Field> field = best_field(words, query))
            found.push_back(
                Candidate{
                    .hit = Hit{.field = *field, .status = StatusSetting::FrontEndBackground},
                    .label = kFrontEndBgTitle
                }
            );
    }
    std::ranges::sort(found);
    std::vector<Hit> hits;
    hits.reserve(found.size());
    for (const Candidate& c : found)
        hits.push_back(c.hit);
    return hits;
}

std::string SettingSearch::path_of(svc::SettingId id) {
    TASTY_SEAT_BODY(SettingSearch);
    const std::optional<SettingGroup> group = setting_group_of(setting_home_of(id));
    return group ? path_of_group(*group) : std::string{};
}

std::string SettingSearch::path_of(StatusSetting status) {
    TASTY_SEAT_BODY(SettingSearch);
    const std::optional<SettingGroup> group = group_of_status(status);
    return group ? path_of_group(*group) : std::string{};
}

}
