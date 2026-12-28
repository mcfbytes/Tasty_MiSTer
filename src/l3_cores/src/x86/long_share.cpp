// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/long_share.h"

#include <algorithm>
#include <cerrno>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "cores/x86/dos_attr.h"
#include "cores/x86/dos_folder_names.h"
#include "cores/x86/dos_name83.h"
#include "cores/x86/dos_word.h"
#include "cores/x86/long_pattern.h"
#include "infra/byte_count.h"
#include "infra/errno.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "svc/file.h"
#include "svc/move_names.h"

namespace mister::cores::x86 {

namespace {

using Facts = svc::FileFacts;
using Reply = LongShareReply;

[[nodiscard]] Reply refused_by_host(const Error& error) noexcept {
    switch (error.os_errno().v) {
        case ENOENT:
            return Reply{DosError::FileNotFound};
        case ENOTDIR:
            return Reply{DosError::PathNotFound};
        case ENOSPC:
            return Reply{DosError::DiskFull};
        default:
            return Reply{DosError::AccessDenied};
    }
}

[[nodiscard]] Reply answer_of(const Ex<void>& done) noexcept {
    return done ? Reply{} : refused_by_host(done.error());
}

[[nodiscard]] bool is_folder(const std::optional<Facts>& facts) noexcept {
    return facts && facts->kind == Facts::Kind::Dir;
}

}

std::optional<LongShare::Place> LongShare::find_path_(
    const HostFileSandbox& share,
    DosFolderNames& names,
    const LongPath& path,
    LastName last
) const {
    if (path.leaves_share())
        return std::nullopt;
    Place at;
    at.facts = share.found(at.path.view());
    std::span<const std::string> rest = path.parts();
    while (!rest.empty()) {
        const std::string_view name = rest.front();
        rest = rest.subspan(1);
        if (!is_folder(at.facts))
            return std::nullopt;
        std::optional<DosFolderNames::Child> child = rest.empty() && last == LastName::Pattern
            ? DosFolderNames::Child{.path = at.path.child(name)}
            : names.child_named(share, at.path, name, DosFolderNames::NameSet::Long);
        if (!child)
            return std::nullopt;
        at.facts = child->facts;
        at.folder = std::exchange(at.path, std::move(child->path));
    }

    if (last == LastName::Host && !share.resolve(at.path.view()))
        return std::nullopt;
    return at;
}

LongShare::Reply LongShare::serve(
    const Request& asked,
    HostFileSandbox& share,
    DosOpenFiles& files,
    DosFolderNames& names
) {
    TASTY_SEAT_BODY(LongShare);
    switch (asked.op) {
        case LongShareOp::Info:
            return info_();
        case LongShareOp::Rmdir:
            return rmdir_(asked, share, names);
        case LongShareOp::Mkdir:
            return mkdir_(asked, share, names);
        case LongShareOp::Chdir:
            return chdir_(asked, share, names);
        case LongShareOp::SetSize:
            return set_size_(asked, files);
        case LongShareOp::SetTime:
            return set_time_(asked, share, names);
        case LongShareOp::GetAttr:
            return get_attr_(asked, share, names);
        case LongShareOp::Rename:
            return rename_(asked, share, names);
        case LongShareOp::Delete:
            return delete_(asked, share, names);
        case LongShareOp::HandleInfo:
            return handle_info_(asked, files);
        case LongShareOp::HandleTime:
            return handle_time_(asked, files);
        case LongShareOp::FindFirst:
            return find_first_(asked, share, names);
        case LongShareOp::FindNext:
            return find_next_(asked, share);
        case LongShareOp::FindClose:
            return find_close_(asked);
        case LongShareOp::Names:
            return names_of_(asked, share, names);
        case LongShareOp::Open:
            return open_(asked, share, files, names);
    }
    return Reply{DosError::Unknown};
}

void LongShare::reset() noexcept {
    TASTY_SEAT_BODY(LongShare);
    searches_.clear();
}

LongShare::Reply LongShare::info_() {
    constexpr std::string_view kMagic = "MLFN";
    constexpr DosWord kVersion{1};

    searches_.clear();
    Reply out;
    out.put_text(kMagic);
    out.put(kVersion);
    out.put(DosWord{});
    return out;
}

LongShare::Reply LongShare::rmdir_(
    const Request& asked,
    HostFileSandbox& share,
    DosFolderNames& names
) const {
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    if (!place || !place->facts)
        return Reply{DosError::PathNotFound};
    if (place->path.is_root())
        return Reply{DosError::AccessDenied};
    return answer_of(share.remove_dir(place->path.view()));
}

LongShare::Reply LongShare::mkdir_(
    const Request& asked,
    HostFileSandbox& share,
    DosFolderNames& names
) const {
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    if (!place)
        return Reply{DosError::PathNotFound};

    if (place->facts)
        return Reply{DosError::AccessDenied};
    return answer_of(share.make_dir(place->path.view()));
}

LongShare::Reply LongShare::chdir_(
    const Request& asked,
    const HostFileSandbox& share,
    DosFolderNames& names
) const {
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    return Reply{place && is_folder(place->facts) ? DosError::None : DosError::PathNotFound};
}

LongShare::Reply LongShare::rename_(
    const Request& asked,
    HostFileSandbox& share,
    DosFolderNames& names
) const {
    const auto from = find_path_(share, names, asked.path, LastName::Host);
    if (!from)
        return Reply{DosError::PathNotFound};
    if (!from->facts)
        return Reply{DosError::FileNotFound};
    const auto to = find_path_(share, names, asked.target, LastName::Host);
    if (!to)
        return Reply{DosError::PathNotFound};
    if (from->path.is_root() || to->path.is_root())
        return Reply{DosError::AccessDenied};
    if (!to->facts) {
        return answer_of(share.move({.from = from->path.view(), .to = to->path.view()}));
    }

    if (!(to->facts->id == from->facts->id))
        return Reply{DosError::AccessDenied};

    const SharePath target = to->folder.child(asked.target.leaf());
    return respell_({.from = from->path.view(), .to = target.view()}, share);
}

LongShare::Reply LongShare::respell_(const svc::MoveNames& names, HostFileSandbox& share) const {
    if (names.from == names.to)
        return Reply{};

    std::string aside{names.from};
    aside.push_back(Name83::kAliasMark);
    if (share.facts(aside))
        return Reply{DosError::AccessDenied};
    if (!share.move({.from = names.from, .to = aside}))
        return Reply{DosError::AccessDenied};

    if (!share.facts(names.to) && share.move({.from = aside, .to = names.to}))
        return Reply{};
    (void)share.move({.from = aside, .to = names.from});
    return Reply{DosError::AccessDenied};
}

LongShare::Reply LongShare::delete_(
    const Request& asked,
    HostFileSandbox& share,
    DosFolderNames& names
) const {
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    if (!place)
        return Reply{DosError::PathNotFound};
    if (!place->facts)
        return Reply{DosError::FileNotFound};
    if (is_folder(place->facts))
        return Reply{DosError::AccessDenied};
    return answer_of(share.remove(place->path.view()));
}

LongShare::Reply LongShare::names_of_(
    const Request& asked,
    const HostFileSandbox& share,
    DosFolderNames& names
) const {
    constexpr char kSeparator = '/';
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    if (!place)
        return Reply{DosError::PathNotFound};
    if (!place->facts)
        return Reply{DosError::FileNotFound};
    Reply out;
    SharePath folder;
    std::string_view rest = place->path.is_root() ? std::string_view{} : place->path.view();
    while (!rest.empty()) {
        const std::string_view name = rest.substr(0, rest.find(kSeparator));
        rest.remove_prefix(std::min(name.size() + 1, rest.size()));
        const auto entry = names.entry_named(share, folder, name, DosFolderNames::NameSet::Long);

        out.put_names(
            entry ? *entry : DosEntry{.host = std::string{name}, .dos = Name83::echoed(name)}
        );
        folder = folder.child(name);
    }
    return out;
}

LongShare::Reply LongShare::get_attr_(
    const Request& asked,
    const HostFileSandbox& share,
    DosFolderNames& names
) const {
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    if (!place)
        return Reply{DosError::PathNotFound};
    if (!place->facts)
        return Reply{DosError::FileNotFound};
    Reply out;
    out.put(LongInfo::of(*place->facts));
    return out;
}

LongShare::Reply LongShare::set_time_(
    const Request& asked,
    HostFileSandbox& share,
    DosFolderNames& names
) const {
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    if (!place)
        return Reply{DosError::PathNotFound};
    if (!place->facts)
        return Reply{DosError::FileNotFound};
    const auto when = asked.stamp.instant();
    if (!when)
        return Reply{};

    if (place->facts->kind == Facts::Kind::Other)
        return Reply{DosError::AccessDenied};
    const auto file = share.open(place->path.view(), svc::OpenMode::Read);
    return Reply{file && (*file)->set_modified(*when) ? DosError::None : DosError::AccessDenied};
}

LongShare::Reply LongShare::handle_info_(const Request& asked, DosOpenFiles& files) const {
    const auto open = files.find(asked.file);
    if (!open)
        return Reply{DosError::InvalidHandle};
    const auto facts = open->file->facts();
    if (!facts)
        return Reply{DosError::InvalidHandle};
    Reply out;
    out.put(LongInfo::of(*facts));
    return out;
}

LongShare::Reply LongShare::handle_time_(const Request& asked, DosOpenFiles& files) const {
    const auto open = files.find(asked.file);
    if (!open)
        return Reply{DosError::InvalidHandle};
    const auto when = asked.stamp.instant();
    if (!when)
        return Reply{};
    return Reply{open->file->set_modified(*when) ? DosError::None : DosError::AccessDenied};
}

LongShare::Reply LongShare::set_size_(const Request& asked, DosOpenFiles& files) const {
    const auto open = files.find(asked.file);
    if (!open)
        return Reply{DosError::InvalidHandle};

    if (!asked.size)
        return Reply{DosError::AccessDenied};
    return answer_of(open->file->set_len(*asked.size));
}

LongShare::Reply LongShare::open_(
    const Request& asked,
    HostFileSandbox& share,
    DosOpenFiles& files,
    DosFolderNames& names
) const {
    const auto place = find_path_(share, names, asked.path, LastName::Host);
    if (!place)
        return Reply{DosError::PathNotFound};
    DosOpenMode::Access access = DosOpenMode::Access::ReadWrite;
    svc::OpenMode mode = svc::OpenMode::Create;
    DosWord result = kSpOpenCreated;
    if (place->facts) {
        if (place->facts->kind != Facts::Kind::File)
            return Reply{DosError::AccessDenied};
        switch (asked.action.if_there) {
            case Request::IfThere::Refuse:
                return Reply{DosError::FileExists};
            case Request::IfThere::Open:
                access = asked.mode.access();
                mode = host_open_mode(access);
                result = kSpOpenOpened;
                break;
            case Request::IfThere::Empty:
                mode = svc::OpenMode::Truncate;
                result = kSpOpenTruncated;
                break;
        }
    } else if (asked.action.if_missing == Request::IfMissing::Refuse) {
        return Reply{DosError::FileNotFound};
    }
    auto file = share.open(place->path.view(), mode);
    if (!file)
        return Reply{DosError::AccessDenied};

    const auto facts = (*file)->facts();
    Reply out;
    out.put(files.add({.file = std::move(*file), .access = access}));
    out.put(result);
    out.put(facts ? LongInfo::of(*facts) : LongInfo{});
    return out;
}

ShareFindKey LongShare::take_find_key_() {
    do {
        last_key_ = last_key_.next();
    } while (std::ranges::contains(searches_, last_key_, &Search::key));
    return last_key_;
}

LongShare::Reply LongShare::find_first_(
    const Request& asked,
    const HostFileSandbox& share,
    DosFolderNames& names
) {
    if (asked.wanted.include == kDosAttrVolume) {

        constexpr infra::ByteCount kLabelZeros{11};
        Reply out;
        out.put(ShareFindKey{});
        out.put(DosCursor{});
        out.put(kDosAttrVolume);
        out.put_zeros(kLabelZeros);
        out.put_names(DosEntry{.host = "MiSTer", .dos = Name83::volume_label()});
        return out;
    }
    const auto place = find_path_(share, names, asked.path, LastName::Pattern);
    if (!place || place->path.is_root())
        return Reply{DosError::PathNotFound};
    const LongPattern pattern{asked.path.leaf(), asked.over};
    Search search{.folder = place->folder, .wanted = asked.wanted};

    if (!search.folder.is_root()) {
        for (const std::string_view dots : {std::string_view{"."}, std::string_view{".."}}) {
            DosEntry entry{.host = std::string{dots}, .dos = Name83::echoed(dots)};
            if (pattern.matches(entry))
                search.entries.push_back(std::move(entry));
        }
    }

    if (auto entries = names.view(share, search.folder)) {
        for (DosEntry& entry : *entries) {
            if (pattern.matches(entry))
                search.entries.push_back(std::move(entry));
        }
    }
    if (search.entries.size() > DosCursor::kNoItem)
        search.entries.resize(DosCursor::kNoItem);

    if (search.entries.size() > 1)
        search.key = take_find_key_();
    const bool any = !search.entries.empty();
    std::optional<Reply> found = next_found_(share, search);
    if (!found) {
        return Reply{
            any || pattern.has_wildcard() ? DosError::NoMoreFiles : DosError::FileNotFound
        };
    }
    if (search.key != ShareFindKey{}) {
        if (searches_.size() == kMostSearches)
            searches_.pop_back();
        searches_.insert(searches_.begin(), std::move(search));
    }
    return std::move(*found);
}

LongShare::Reply LongShare::find_next_(const Request& asked, const HostFileSandbox& share) {
    const auto it = std::ranges::find(searches_, asked.find, &Search::key);
    if (it == searches_.end())
        return Reply{DosError::NoMoreFiles};
    std::rotate(searches_.begin(), it, it + 1);
    Search& search = searches_.front();
    if (asked.after)
        search.next = asked.after->next();
    std::optional<Reply> found = next_found_(share, search);
    return found ? std::move(*found) : Reply{DosError::NoMoreFiles};
}

LongShare::Reply LongShare::find_close_(const Request& asked) {
    std::erase_if(searches_, [&asked](const Search& search) { return search.key == asked.find; });
    return Reply{};
}

std::optional<LongShare::Reply> LongShare::next_found_(
    const HostFileSandbox& share,
    Search& search
) const {
    while (const infra::OptRef<const DosEntry> entry = search.next.in<DosEntry>(search.entries)) {
        const DosCursor at = std::exchange(search.next, search.next.next());
        const auto facts = share.found(search.folder.child(entry->host).view());
        if (!facts || facts->kind == Facts::Kind::Other)
            continue;
        const LongInfo info = LongInfo::of(*facts);
        if (!search.wanted.takes(info.attr))
            continue;
        Reply out;
        out.put(search.key);
        out.put(at);
        out.put(info);
        out.put_names(*entry);
        return out;
    }
    return std::nullopt;
}

}
