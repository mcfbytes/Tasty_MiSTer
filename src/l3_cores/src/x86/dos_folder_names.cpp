// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/dos_folder_names.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

#include "infra/ascii.h"
#include "infra/decimal_text.h"
#include "infra/utf16.h"
#include "infra/utf8_seq.h"

namespace mister::cores::x86 {

namespace {

constexpr char kUnshown = '_';

struct Naming {
    std::string host{};
    std::optional<Name83> dos{};
};

[[nodiscard]] char alias_letter(std::string_view one) noexcept {

    constexpr std::string_view
        kLatin = "AAAAAAACEEEEIIIIDNOOOOO_OUUUUYTSAAAAAAACEEEEIIIIDNOOOOO_OUUUUYTY";
    constexpr std::size_t kTailBits = 0x3F;
    static_assert(kLatin.size() == kTailBits + 1);
    if (one.size() == 1)
        return Name83::takes(one[0]) ? infra::ascii_upper(one[0]) : kUnshown;
    if (one.size() == 2 && one[0] == '\xC3') {
        return kLatin[static_cast<unsigned char>(one[1]) & kTailBits];
    }
    if (one == "\xC5\x92" || one == "\xC5\x93")
        return 'O';
    return kUnshown;
}

[[nodiscard]] std::string alias_text(std::string_view host) {
    std::string out;
    while (!host.empty()) {
        const std::optional<std::string_view> head = infra::utf8_head(host);
        const std::string_view one = head && !head->empty() ? *head : host.substr(0, 1);
        host.remove_prefix(one.size());
        if (one == " " || one == ".")
            continue;
        out.push_back(alias_letter(one));
    }
    return out;
}

class TakenNames {
public:
    [[nodiscard]] bool take(const Name83& name) { return taken_.insert(name).second; }

    [[nodiscard]] Name83 alias_for(std::string_view host) {
        constexpr std::uint32_t kTooMany = 1'000'000;
        constexpr std::size_t kStemLetters = 6;
        const std::size_t dot = std::min(host.rfind('.'), host.size());
        std::string base = alias_text(host.substr(0, dot));
        const std::string ext = alias_text(host.substr(dot)).substr(0, Name83::kExtBytes);
        if (base.empty())
            base.push_back(kUnshown);

        std::uint32_t& next = next_number_[base.substr(0, kStemLetters) + '.' + ext];
        for (next = std::max(next, 1u); next < kTooMany; ++next) {
            const infra::DecimalText number{next};
            const std::size_t room = Name83::kNameBytes - 1 - number.view().size();
            std::string stem = base.substr(0, room);
            stem.push_back(Name83::kAliasMark);
            stem.append(number.view());
            const Name83 name = Name83::spelled({.base = stem, .ext = ext});
            if (take(name))
                return name;
        }
        Name83 none{};
        none.text.fill(kUnshown);
        return none;
    }

private:
    std::set<Name83> taken_{};
    std::map<std::string, std::uint32_t, std::less<>> next_number_{};
};

using Entries = std::vector<DosEntry>;

[[nodiscard]] Entries::const_iterator by_dos_name(const Entries& entries, std::string_view name) {
    const std::optional<Name83> dos = Name83::asked(name);
    return dos ? std::ranges::find(entries, *dos, &DosEntry::dos) : entries.end();
}

[[nodiscard]] Entries::const_iterator by_long_name(const Entries& entries, std::string_view name) {
    const auto it = std::ranges::find_if(entries, [name](const DosEntry& entry) {
        return entry.host == name;
    });
    if (it != entries.end())
        return it;
    const std::optional<Name83> dos = Name83::asked(name);
    const std::u16string units = infra::utf16_of(name);
    return std::ranges::find_if(entries, [&dos, &units](const DosEntry& entry) {
        return (dos && entry.dos == *dos) || infra::utf16_ieq(infra::utf16_of(entry.host), units);
    });
}

}

Ex<std::vector<DosEntry>> DosFolderNames::view(
    const HostFileSandbox& share,
    const SharePath& folder
) {
    TASTY_SEAT_BODY(DosFolderNames);
    auto names = share.names(folder.view());
    if (!names)
        return std::unexpected(names.error());
    std::erase_if(*names, [](const std::string& name) { return name.starts_with('.'); });
    std::ranges::sort(*names);

    TakenNames taken;
    std::vector<Naming> namings;
    namings.reserve(names->size());
    for (std::string& name : *names) {
        std::optional<Name83> dos = Name83::exact(name);
        if (dos && !taken.take(*dos))
            dos.reset();
        namings.push_back(Naming{.host = std::move(name), .dos = dos});
    }

    Folder now{.key = std::string{folder.view()}};
    std::ranges::transform(now.key, now.key.begin(), infra::ascii_upper);
    const Aliases before = take_(now.key);
    for (Naming& naming : namings) {
        if (naming.dos)
            continue;
        const auto known = before.find(naming.host);
        if (known == before.end() || !taken.take(known->second))
            continue;
        naming.dos = known->second;
        now.aliases.insert(*known);
    }
    std::vector<DosEntry> out;
    out.reserve(namings.size());
    for (Naming& naming : namings) {
        if (!naming.dos) {
            naming.dos = taken.alias_for(naming.host);
            now.aliases.emplace(naming.host, *naming.dos);
        }
        out.push_back(DosEntry{.host = std::move(naming.host), .dos = *naming.dos});
    }
    keep_(std::move(now));
    return out;
}

std::optional<DosEntry> DosFolderNames::entry_named(
    const HostFileSandbox& share,
    const SharePath& folder,
    std::string_view name,
    NameSet spelled
) {
    TASTY_SEAT_BODY(DosFolderNames);
    const auto entries = view(share, folder);
    if (!entries)
        return std::nullopt;
    const auto it = spelled == NameSet::Long ? by_long_name(*entries, name)
                                             : by_dos_name(*entries, name);
    if (it == entries->end())
        return std::nullopt;
    return *it;
}

DosFolderNames::Child DosFolderNames::child_at_(
    const HostFileSandbox& share,
    SharePath path
) const {
    Child out{.path = std::move(path)};
    out.facts = share.found(out.path.view());
    return out;
}

std::optional<DosFolderNames::Child> DosFolderNames::child_named(
    const HostFileSandbox& share,
    const SharePath& folder,
    std::string_view name,
    NameSet spelled
) {
    TASTY_SEAT_BODY(DosFolderNames);

    if (!name.contains(Name83::kAliasMark)) {
        Child there = child_at_(share, folder.child(name));
        if (there.facts)
            return there;
    }
    if (const auto entry = entry_named(share, folder, name, spelled)) {
        return child_at_(share, folder.child(entry->host));
    }

    Child as_spelled = child_at_(share, folder.child(name));
    if (as_spelled.facts)
        return std::nullopt;
    return as_spelled;
}

void DosFolderNames::clear() noexcept {
    TASTY_SEAT_BODY(DosFolderNames);
    folders_.clear();
}

DosFolderNames::Aliases DosFolderNames::take_(const std::string& key) {
    const auto it = std::ranges::find(folders_, key, &Folder::key);
    if (it == folders_.end())
        return {};
    Aliases out = std::move(it->aliases);
    folders_.erase(it);
    return out;
}

void DosFolderNames::keep_(Folder folder) {
    if (folder.aliases.empty())
        return;
    if (folders_.size() == kMostFolders)
        folders_.pop_back();
    folders_.insert(folders_.begin(), std::move(folder));
}

}
