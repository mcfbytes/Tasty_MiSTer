// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/vfs.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/vfs.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <utility>

#include "browse_rules.h"
#include "infra/errno.h"
#include "infra/file_mode.h"
#include "infra/prelude.h"
#include "infra/rename_files.h"
#include "infra/unique_fd.h"
#include "os/block_device.h"
#include "os/dir_walk.h"
#include "os/file_create.h"
#include "os/file_time.h"
#include "os/replace_file.h"
#include "posix_file.h"
#include "svc/card_dirs.h"
#include "svc/game_asset_finder.h"
#include "svc/vfs_source.h"
#include "vfs_detail.h"
#include "vfs_stat.h"
#include "vfs_zip.h"

static_assert(sizeof(::off_t) >= 8, "_FILE_OFFSET_BITS=64 is required (warnings.cmake)");

namespace mister::svc {

using detail::compose;
using detail::facts_of;
using detail::path_exists;
using detail::path_is_dir;
using detail::path_is_regular;
using detail::size_of;
using detail::zip_archive_opens;
using detail::zip_has_folder;
using detail::zip_list;
using detail::zip_make_archive;
using detail::zip_open_member;
using detail::zip_open_member_by_crc;

using infra::ieq;
using infra::istarts_with;

namespace {

constexpr std::string_view kMediaDir = "/media";
constexpr std::string_view kNetworkDir = "/media/network";
constexpr std::string_view kCifsDir = "cifs";

constexpr std::uint8_t kUsbRootSlots = 4;

constexpr unsigned long kExt4SuperMagic = 0xEF53UL;

bool usb_mounted(UsbSlot slot, std::string_view media_dir) {
    const std::string path = slot.path_in(media_dir);

    struct ::stat self{};
    if (::stat(path.c_str(), &self) != 0)
        return false;
    if (!S_ISDIR(self.st_mode))
        return false;

    struct ::stat parent{};
    if (::stat(std::string(media_dir).c_str(), &parent) != 0)
        return false;
    if (self.st_dev == parent.st_dev)
        return false;

    struct ::statfs fs{};
    if (::statfs(path.c_str(), &fs) != 0)
        return false;
    return static_cast<unsigned long>(fs.f_type) != kExt4SuperMagic;
}

struct RelPath {
    std::string_view base{};
    std::string_view rel{};
};

std::optional<std::string> fold_case_lookup(const RelPath& path) {
    const std::string_view rel = path.rel;
    std::string cur(path.base);
    while (cur.size() > 1 && cur.back() == '/')
        cur.pop_back();

    std::size_t i = 0;
    while (i < rel.size()) {
        std::size_t j = rel.find('/', i);
        if (j == std::string_view::npos)
            j = rel.size();
        const std::string_view comp = rel.substr(i, j - i);
        i = j + 1;
        if (comp.empty() || comp == ".")
            continue;

        std::string exact = cur;
        exact.push_back('/');
        exact.append(comp);
        if (path_exists(exact)) {
            cur = std::move(exact);
            continue;
        }

        auto walk = os::DirWalk::open(cur.c_str());
        if (!walk)
            return std::nullopt;
        std::string hit;
        for (auto entry = walk->next(); entry && *entry; entry = walk->next()) {
            if (ieq((*entry)->name, comp)) {
                hit = (*entry)->name;
                break;
            }
        }
        if (hit.empty())
            return std::nullopt;
        cur.push_back('/');
        cur.append(hit);
    }
    return cur;
}

std::optional<std::string> probe_in(const RelPath& path, bool fold) {
    std::string cand = compose(path.base, path.rel);
    if (path_exists(cand))
        return cand;
    if (!fold)
        return std::nullopt;
    return fold_case_lookup(path);
}

std::string directory_of(SearchDir place, std::string_view root) {
    switch (place) {
        case SearchDir::CurrentRoot:
            return std::string(root);
        case SearchDir::SdRoot:
            return std::string(kSdRoot);
        case SearchDir::Usb0:
            return UsbSlot{0}.path();
        case SearchDir::Usb1:
            return UsbSlot{1}.path();
        case SearchDir::Usb2:
            return UsbSlot{2}.path();
        case SearchDir::Usb3:
            return UsbSlot{3}.path();
        case SearchDir::Usb4:
            return UsbSlot{4}.path();
        case SearchDir::Usb5:
            return UsbSlot{5}.path();
        case SearchDir::Network:
            return std::string(kNetworkDir);
        case SearchDir::Cifs:
            return compose(root, kCifsDir);
        case SearchDir::ConfigDir:
            return compose(root, kConfigDir);
    }
    std::unreachable();
}

}

namespace {

std::expected<UniqueFd, infra::Errno> open_in_mode(const char* path, OpenMode m) noexcept {
    using os::OpenFlags;
    constexpr OpenFlags kRead = OpenFlags::read_only();
    constexpr OpenFlags kReadWrite = OpenFlags::read_write();
    constexpr OpenFlags kCreate = OpenFlags::read_write().creating();
    constexpr OpenFlags kTruncate = kCreate.truncating();
    constexpr OpenFlags kSync = kTruncate.synced();
    static_assert(kRead.open_word() == (O_RDONLY | O_CLOEXEC));
    static_assert(kReadWrite.open_word() == (O_RDWR | O_CLOEXEC));
    static_assert(kCreate.open_word() == (O_RDWR | O_CREAT | O_CLOEXEC));
    static_assert(kTruncate.open_word() == (O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC));
    static_assert(kSync.open_word() == (O_RDWR | O_CREAT | O_TRUNC | O_SYNC | O_CLOEXEC));
    switch (m) {
        case OpenMode::Read:
        case OpenMode::ReadWhole:
            return os::open_existing(path, kRead);
        case OpenMode::ReadWrite:
            return os::open_existing(path, kReadWrite);
        case OpenMode::Create:
            return os::open_created(path, kCreate, infra::kInheritedDirMode);
        case OpenMode::Truncate:
            return os::open_created(path, kTruncate, infra::kInheritedDirMode);
        case OpenMode::Sync:
            return os::open_created(path, kSync, infra::kInheritedDirMode);
    }
    return os::open_existing(path, kRead);
}

Ex<std::unique_ptr<IFile>> hinted_whole(Ex<std::unique_ptr<IFile>> f) {
    if (f)
        (void)(*f)->advise(IFile::Access::Sequential, proto::kFileStart, FileSize{});
    return f;
}

class FilesystemSource final : public VfsSource {
public:
    explicit FilesystemSource(std::shared_ptr<DurabilityCounters> counters)
        : counters_(std::move(counters)) {}

    [[nodiscard]] Ex<std::unique_ptr<IFile>> open(
        const std::string& full,
        OpenMode mode
    ) const override {

        const asset_name::ZipSplit zs = asset_name::zip_split(full);
        if (zs.zipped) {

            if (!opens_read_only(mode)) {
                return std::unexpected(
                    Error{Errc::io, ERR_SITE(), static_cast<std::uint32_t>(EROFS)}
                );
            }
            if (zs.member.empty()) {
                return std::unexpected(
                    Error{Errc::io, ERR_SITE(), static_cast<std::uint32_t>(EISDIR)}
                );
            }
            if (detail::has_nested_zip(full)) {
                return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
            }
            return zip_open_member(std::string(zs.archive), std::string(zs.member));
        }
        return open_named(full, mode);
    }

    [[nodiscard]] Ex<std::unique_ptr<IFile>> open_named(
        const std::string& full,
        OpenMode mode
    ) const override {
        auto opened = open_in_mode(full.c_str(), mode);
        if (!opened) {

            if (opened.error() == infra::Errno{ENOENT})
                return std::unexpected(opened.error().refusal(Errc::not_found, ERR_SITE()));
            return std::unexpected(opened.error().refusal(Errc::os, ERR_SITE()));
        }
        UniqueFd fd{std::move(*opened)};

        struct ::stat st{};
        if (::fstat(fd.get(), &st) != 0) {
            const auto e = static_cast<std::uint32_t>(errno);
            return std::unexpected(Error{Errc::os, ERR_SITE(), e});
        }

        detail::FileKind kind = detail::FileKind::Real;
        std::optional<FileSize> fixed;

        if (istarts_with(full, "/dev/shm/")) {

            kind = detail::FileKind::Shm;
        } else if (S_ISBLK(st.st_mode) || (st.st_rdev != 0 && st.st_size == 0)) {

            kind = detail::FileKind::BlockDev;
            const Ex<FileSize> bytes = os::BlockDevice::borrow(fd.get()).size_bytes();
            if (!bytes)
                return std::unexpected(bytes.error());
            fixed = *bytes;
        }

        const bool unlink_at_close = (kind == detail::FileKind::Shm) && mode_creates(mode);
        std::unique_ptr<IFile> file(new detail::PosixFile(
            static_cast<UniqueFd&&>(fd),
            kind,
            fixed,
            full,
            unlink_at_close,
            counters_
        ));
        return file;
    }

    [[nodiscard]] std::unique_ptr<IFile> open_member_by_crc(
        std::string_view archive,
        Crc32 crc
    ) const override {
        if (auto opened = zip_open_member_by_crc(std::string(archive), crc); opened)
            return std::move(*opened);
        return nullptr;
    }

private:
    std::shared_ptr<DurabilityCounters> counters_;
};

}

std::string UsbSlot::path() const {
    return path_in(kMediaDir);
}

std::string UsbSlot::path_in(std::string_view media_dir) const {
    std::string s{media_dir};
    s += "/usb";
    s.push_back(static_cast<char>('0' + v));
    return s;
}

std::optional<UsbSlot> first_usb_drive(std::string_view media_dir) {
    for (std::uint8_t i = 0; i < kUsbRootSlots; ++i) {
        const UsbSlot slot{i};
        if (usb_mounted(slot, media_dir))
            return slot;
    }
    return std::nullopt;
}

Ex<Vfs> Vfs::create(RootChoice choice) {
    if (choice == RootChoice::Sd)
        return Vfs{StorageRoot{}, std::string(kSdRoot)};

    if (const std::optional<UsbSlot> slot = first_usb_drive(kMediaDir))
        return Vfs{StorageRoot{.usb = slot}, slot->path()};
    return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
}

Ex<Vfs> Vfs::create_host(std::string_view root_path) {
    if (root_path.empty() || root_path.front() != '/') {
        return std::unexpected(Error{Errc::io, ERR_SITE(), static_cast<std::uint32_t>(EINVAL)});
    }
    std::string path(root_path);
    while (path.size() > 1 && path.back() == '/')
        path.pop_back();
    if (!path_is_dir(path)) {
        return std::unexpected(
            Error{Errc::not_found, ERR_SITE(), static_cast<std::uint32_t>(ENOENT)}
        );
    }
    return Vfs{StorageRoot{}, std::move(path)};
}

Ex<std::string> Vfs::resolve(std::string_view rel, const SearchPolicy& policy) const {
    if (!rel.empty() && rel.front() == '/') {
        return std::string(rel);
    }
    if (policy.order.empty()) {
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    }

    for (const SearchDir place : policy.order) {
        if (auto hit = probe_in(
                {.base = directory_of(place, root_path_), .rel = rel},
                policy.case_insensitive
            ))
            return *std::move(hit);
    }
    return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
}

std::optional<std::string> Vfs::find_in(const Leaf& leaf) const {
    if (leaf.dir.empty() || leaf.name.empty())
        return std::nullopt;
    const std::string base = compose(root_path_, leaf.dir);
    return probe_in({.base = base, .rel = leaf.name}, true);
}

Ex<std::unique_ptr<IFile>> Vfs::open(std::string_view path, OpenMode mode) const {
    if (!opens_read_only(mode))
        return std::unexpected(read_only_refusal(mode, ERR_SITE()));
    auto f = open_backend_(path, mode);
    if (mode == OpenMode::ReadWhole)
        return hinted_whole(std::move(f));
    return f;
}

Ex<std::unique_ptr<IFile>> Vfs::open_read(std::string_view path) const {
    return open(path, OpenMode::Read);
}

Ex<std::unique_ptr<IFile>> Vfs::open_write_(std::string_view path, OpenMode mode) const {
    return open_backend_(path, mode);
}

Ex<std::unique_ptr<IFile>> Vfs::open_named_(std::string_view path, OpenMode mode) const {
    const std::string full = compose(root_path_, path);
    return source_->open_named(full, mode);
}

Ex<std::unique_ptr<IFile>> Vfs::open_named(std::string_view path, OpenMode mode) const {
    if (!opens_read_only(mode))
        return std::unexpected(read_only_refusal(mode, ERR_SITE()));
    return open_named_(path, mode);
}

Ex<std::unique_ptr<IFile>> Vfs::open_backend_(std::string_view path, OpenMode mode) const {
    const std::string full = compose(root_path_, path);
    return source_->open(full, mode);
}

Ex<std::unique_ptr<IFile>> ArchiveOpener::open_by_crc(std::string_view path, Crc32 crc) const {
    if (crc.declared()) {
        const std::string full = compose(card_.root_path(), path);
        const asset_name::ZipSplit zs = asset_name::zip_split(full);
        if (zs.zipped && !zs.member.empty() && !detail::has_nested_zip(full)) {

            if (auto hit = card_.source_->open_member_by_crc(zs.archive, crc))
                return hit;
        }
    }
    return card_.open(path, OpenMode::Read);
}

Ex<std::unique_ptr<IArchive>> ArchiveOpener::open(
    std::string_view path,
    std::size_t max_entries
) const {
    const std::string full = compose(card_.root_path(), path);
    return zip_make_archive(full, max_entries);
}

bool StorageProbe::dir_exists(std::string_view path) const noexcept {
    return path_is_dir(compose(card_.root_path(), path));
}

bool StorageProbe::file_exists(std::string_view path) const noexcept {
    return path_is_regular(compose(card_.root_path(), path));
}

Ex<StorageProbe::Presence> StorageProbe::presence(std::string_view path) const {
    const std::string full = compose(card_.root_path(), path);
    struct ::stat st{};
    if (::stat(full.c_str(), &st) == 0)
        return S_ISREG(st.st_mode) ? Presence::Present : Presence::Absent;
    const infra::Errno why{errno};

    if (why == infra::Errno{ENOTDIR} || why == infra::Errno{ENAMETOOLONG})
        return Presence::Absent;

    if (why == infra::Errno{ENOENT} && ::lstat(full.c_str(), &st) != 0)
        return Presence::Absent;
    return std::unexpected(why.refusal(Errc::os, ERR_SITE()));
}

bool StorageProbe::content_dir_exists(std::string_view path) const noexcept {
    const std::string full = compose(card_.root_path(), path);
    const asset_name::ZipSplit zs = asset_name::zip_split(full);
    if (!zs.zipped)
        return path_is_dir(full);
    return zip_has_folder(std::string(zs.archive), std::string(zs.member));
}

bool StorageProbe::content_file_exists(std::string_view path) const noexcept {
    const std::string full = compose(card_.root_path(), path);
    const asset_name::ZipSplit zs = asset_name::zip_split(full);
    if (!zs.zipped)
        return path_is_regular(full);
    return detail::ZipMembers{}.has(std::string(zs.archive), std::string(zs.member));
}

std::vector<bool> StorageProbe::content_files_exist(std::span<const std::string> paths) const {
    std::vector<bool> out;
    out.reserve(paths.size());
    detail::ZipMembers archive;
    for (const std::string& path : paths) {
        const std::string full = compose(card_.root_path(), path);
        const asset_name::ZipSplit zs = asset_name::zip_split(full);
        if (!zs.zipped) {
            out.push_back(path_is_regular(full));
            continue;
        }
        out.push_back(archive.has(std::string(zs.archive), std::string(zs.member)));
    }
    return out;
}

StorageProbe::NameKind StorageProbe::name_kind(std::string_view path) const noexcept {
    const std::string full = compose(card_.root_path(), path);
    struct ::stat st{};
    if (::lstat(full.c_str(), &st) != 0)
        return errno == ENOENT ? NameKind::Absent : NameKind::Other;
    return S_ISREG(st.st_mode) ? NameKind::PlainFile : NameKind::Other;
}

Ex<std::string> StorageProbe::canonical(std::string_view path) const {
    const std::string full = compose(card_.root_path(), path);
    std::array<char, PATH_MAX> real{};
    if (::realpath(full.c_str(), real.data()) == nullptr) {
        return std::unexpected(infra::Errno{errno}.refusal(Errc::not_found, ERR_SITE()));
    }
    return std::string(real.data());
}

Ex<std::chrono::sys_seconds> StorageProbe::modified(std::string_view path) const {
    const std::string full = compose(card_.root_path(), path);
    struct ::stat st{};
    if (::stat(full.c_str(), &st) != 0) {
        return std::unexpected(Error{Errc::os, ERR_SITE(), static_cast<std::uint32_t>(errno)});
    }

    return std::chrono::floor<std::chrono::seconds>(os::mtime_of(st));
}

Ex<FileFacts> StorageProbe::facts(std::string_view path) const {
    const std::string full = compose(card_.root_path(), path);
    struct ::stat st{};
    if (::stat(full.c_str(), &st) != 0) {
        return std::unexpected(infra::Errno{errno}.refusal(Errc::os, ERR_SITE()));
    }
    return facts_of(st);
}

bool StorageProbe::write_protected(std::string_view path) const {
    const Ex<FileFacts> found = facts(path);
    return found && !found->owner_may_write;
}

Ex<std::vector<DirEntry>> Vfs::scan(std::string_view dir, const ScanFilter& f) const {
    using Kind = os::DirWalk::Kind;
    const std::string full = compose(root_path_, dir);

    if (detail::has_nested_zip(full)) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    const asset_name::ZipSplit zs = asset_name::zip_split(full);
    if (zs.zipped) {
        auto listing = zip_list(std::string(zs.archive));
        if (!listing)
            return std::unexpected(listing.error());
        return detail::zip_folder_entries(zs.member, listing->members, f);
    }

    auto walk = os::DirWalk::open(full.c_str());
    if (!walk)
        return std::unexpected(walk.error());

    std::vector<DirEntry> out;
    const detail::BrowseDepth depth = dir.empty() ? detail::BrowseDepth::Root
                                                  : detail::BrowseDepth::Nested;

    for (;;) {
        const auto entry = walk->next();
        if (!entry)
            return std::unexpected(entry.error());
        if (!*entry)
            break;
        const auto [name, listed] = **entry;
        if (name == ".")
            continue;

        std::optional<detail::EntryKind> kind;
        bool have_st = false;
        struct ::stat st{};
        if (listed == Kind::Directory) {
            kind = detail::EntryKind::Dir;
        } else if (listed == Kind::Regular) {
            kind = detail::EntryKind::File;
        }
        if (listed == Kind::Link || listed == Kind::Regular || listed == Kind::Unknown) {
            std::string child = full;
            child.push_back('/');
            child.append(name);
            if (::stat(child.c_str(), &st) == 0) {
                have_st = true;
                if (S_ISDIR(st.st_mode)) {
                    kind = detail::EntryKind::Dir;
                } else if (S_ISREG(st.st_mode)) {
                    kind = detail::EntryKind::File;
                }
            }
        }
        if (!kind)
            continue;

        const detail::Admit verdict = detail::admit_entry(name, *kind, depth, f);
        if (verdict == detail::Admit::Reject)
            continue;

        DirEntry e;
        e.name = std::string(name);
        e.is_dir = (verdict == detail::Admit::KeepDir);
        e.is_zip_member = false;

        if (!e.is_dir && have_st) {
            e.size = size_of(st);
        }
        out.push_back(std::move(e));
    }

    std::stable_sort(out.begin(), out.end(), detail::dirent_less);
    return out;
}

Ex<std::vector<std::string>> Vfs::names_in(std::string_view dir) const {
    const std::string full = compose(root_path_, dir);
    auto walk = os::DirWalk::open(full.c_str());
    if (!walk)
        return std::unexpected(walk.error());

    std::vector<std::string> out;
    for (;;) {
        const auto entry = walk->next();
        if (!entry)
            return std::unexpected(entry.error());
        if (!*entry)
            break;
        const std::string_view name = (*entry)->name;
        if (name == "." || name == "..")
            continue;
        out.emplace_back(name);
    }
    return out;
}

Ex<std::vector<DirEntry>> Vfs::list_names(std::string_view dir) const {
    auto names = names_in(dir);
    if (!names)
        return std::unexpected(names.error());

    const std::string full = compose(root_path_, dir);
    std::vector<DirEntry> out;
    out.reserve(names->size());
    for (std::string& name : *names) {
        std::string child = full;
        child.push_back('/');
        child.append(name);
        DirEntry e;
        e.name = std::move(name);
        struct ::stat st{};
        if (::stat(child.c_str(), &st) == 0) {
            e.is_dir = S_ISDIR(st.st_mode);
            if (!e.is_dir)
                e.size = size_of(st);
        }
        out.push_back(std::move(e));
    }
    return out;
}

Ex<void> Vfs::ensure_dir_(std::string_view rel) const {
    const std::string full = compose(root_path_, rel);

    std::string cur;
    if (!full.empty() && full.front() == '/')
        cur.push_back('/');

    std::size_t i = cur.empty() ? 0 : 1;
    while (i < full.size()) {
        std::size_t j = full.find('/', i);
        if (j == std::string::npos)
            j = full.size();
        const std::string_view comp(full.data() + i, j - i);
        i = j + 1;
        if (comp.empty())
            continue;

        if (!cur.empty() && cur.back() != '/')
            cur.push_back('/');
        cur.append(comp);

        const auto made = os::make_dir(cur.c_str(), infra::kInheritedDirMode);
        if (!made)
            return std::unexpected(made.error().refusal(Errc::os, ERR_SITE()));

        if (*made == os::DirMade::Created)
            durable_.sync_dir_containing(cur);
    }
    return {};
}

Ex<void> Vfs::replace_(const RenameFiles& names) const {
    return durable_.replace(names.tmp, names.dest);
}

void Vfs::sync_parent_dir_(std::string_view path) const noexcept {
    durable_.sync_parent_dir(path);
}

Ex<void> Vfs::remove_(std::string_view rel) const {
    const std::string full = compose(root_path_, rel);
    if (const auto removed = os::remove_file(full.c_str()); !removed) {
        return std::unexpected(removed.error().refusal(Errc::os, ERR_SITE()));
    }
    return {};
}

Ex<void> Vfs::remove_dir_(std::string_view rel) const {
    const std::string full = compose(root_path_, rel);
    if (const auto removed = os::remove_dir(full.c_str()); !removed) {
        return std::unexpected(removed.error().refusal(Errc::os, ERR_SITE()));
    }
    return {};
}

Ex<void> Vfs::move_(const MoveNames& names) const {
    const std::string from = compose(root_path_, names.from);
    const std::string to = compose(root_path_, names.to);
    if (const auto moved = os::rename_over(infra::RenameFiles{from, to}); !moved) {
        return std::unexpected(moved.error().refusal(Errc::os, ERR_SITE()));
    }
    return {};
}

Ex<StorageProbe::Space> StorageProbe::space(std::string_view path) const {
    const std::string full = compose(card_.root_path(), path);
    struct ::statvfs st{};
    if (::statvfs(full.c_str(), &st) != 0) {
        return std::unexpected(infra::Errno{errno}.refusal(Errc::os, ERR_SITE()));
    }
    const std::uint64_t block = st.f_bsize;
    return Space{
        .total = FileSize{block * st.f_blocks},
        .available = FileSize{block * st.f_bavail}
    };
}

Ex<std::string> Vfs::find_game_asset(const AssetQuery& q) const {
    return GameAssetFinder{root_path_}.find(q);
}

Vfs::~Vfs() = default;
Vfs::Vfs(Vfs&&) noexcept = default;

Vfs::Vfs(StorageRoot root, std::string root_path)
    : root_(root),
      root_path_(std::move(root_path)),
      durable_(root_path_),
      source_(std::make_unique<FilesystemSource>(durable_.counters())) {}

}
