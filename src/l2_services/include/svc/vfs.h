// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "infra/affine.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/archive.h"
#include "svc/asset_query.h"
#include "svc/dir_entry.h"
#include "svc/durable_write.h"
#include "svc/file.h"
#include "svc/file_facts.h"
#include "svc/image_opener.h"
#include "svc/move_names.h"
#include "svc/rename_files.h"
#include "svc/scan_filter.h"
#include "svc/search_policy.h"
#include "svc/types.h"

namespace mister::svc {

class VfsSource;
class CardWriter;
class Vfs;

using proto::FileSize;

struct UsbSlot {
    std::uint8_t v = 0;

    [[nodiscard]] std::string path() const;
    [[nodiscard]] std::string path_in(std::string_view media_dir) const;
    friend constexpr bool operator==(UsbSlot, UsbSlot) = default;
};

[[nodiscard]] std::optional<UsbSlot> first_usb_drive(std::string_view media_dir);

enum class RootChoice { Sd, Usb };

struct StorageRoot {
    std::optional<UsbSlot> usb;

    [[nodiscard]] bool on_usb() const noexcept { return usb.has_value(); }
};

class StorageProbe {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    explicit StorageProbe(const Vfs& card) noexcept : card_(card) {}

    bool dir_exists(std::string_view path) const noexcept;
    bool file_exists(std::string_view path) const noexcept;

    enum class Presence : std::uint8_t { Absent, Present };
    [[nodiscard]] Ex<Presence> presence(std::string_view path) const;

    bool content_dir_exists(std::string_view path) const noexcept;
    bool content_file_exists(std::string_view path) const noexcept;

    [[nodiscard]] std::vector<bool> content_files_exist(std::span<const std::string> paths) const;

    enum class NameKind : std::uint8_t { Absent, PlainFile, Other };
    [[nodiscard]] NameKind name_kind(std::string_view path) const noexcept;

    [[nodiscard]] Ex<std::string> canonical(std::string_view path) const;

    [[nodiscard]] Ex<std::chrono::sys_seconds> modified(std::string_view path) const;

    [[nodiscard]] Ex<FileFacts> facts(std::string_view path) const;

    [[nodiscard]] bool write_protected(std::string_view path) const;

    struct Space {
        FileSize total{};
        FileSize available{};

        [[nodiscard]] constexpr FileSize used() const noexcept {
            return infra::affine::saturating_sub(total, available);
        }
    };

    [[nodiscard]] Ex<Space> space(std::string_view path) const;

private:
    const Vfs& card_;
};

class ArchiveOpener {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    explicit ArchiveOpener(const Vfs& card) noexcept : card_(card) {}

    [[nodiscard]] Ex<std::unique_ptr<IFile>> open_by_crc(std::string_view path, Crc32 crc) const;

    [[nodiscard]] Ex<std::unique_ptr<IArchive>> open(
        std::string_view path,
        std::size_t max_entries
    ) const;

private:
    const Vfs& card_;
};

class Vfs : public IImageOpener {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    ~Vfs() override;
    Vfs(Vfs&&) noexcept;
    Vfs& operator=(Vfs&&) = delete;
    Vfs(const Vfs&) = delete;
    Vfs& operator=(const Vfs&) = delete;

    [[nodiscard]] static Ex<Vfs> create(RootChoice choice);

    [[nodiscard]] static Ex<Vfs> create_host(std::string_view root_path);

    const std::string& root_path() const noexcept { return root_path_; }

    const StorageRoot& root() const noexcept { return root_; }

    [[nodiscard]] StorageProbe probe() const noexcept { return StorageProbe{*this}; }

    [[nodiscard]] ArchiveOpener archives() const noexcept { return ArchiveOpener{*this}; }

    [[nodiscard]] Ex<std::string> resolve(std::string_view rel, const SearchPolicy& policy) const;

    struct Leaf {
        std::string_view dir{};
        std::string_view name{};
    };

    [[nodiscard]] std::optional<std::string> find_in(const Leaf& leaf) const;

    Ex<std::unique_ptr<IFile>> open(std::string_view path, OpenMode mode) const;

    [[nodiscard]] Ex<std::unique_ptr<IFile>> open_read(std::string_view path) const override;

    Ex<std::vector<DirEntry>> scan(std::string_view dir, const ScanFilter& f) const;

    [[nodiscard]] Ex<std::vector<DirEntry>> list_names(std::string_view dir) const;

    [[nodiscard]] Ex<std::vector<std::string>> names_in(std::string_view dir) const;
    [[nodiscard]] Ex<std::unique_ptr<IFile>> open_named(std::string_view path, OpenMode mode) const;

    using AssetQuery = svc::AssetQuery;
    [[nodiscard]] Ex<std::string> find_game_asset(const AssetQuery& q) const;

private:
    friend struct VfsTestAccess;
    friend class CardWriter;
    friend class ArchiveOpener;

    Vfs(StorageRoot root, std::string root_path);

    Ex<std::unique_ptr<IFile>> open_backend_(std::string_view path, OpenMode mode) const;

    Ex<std::unique_ptr<IFile>> open_named_(std::string_view path, OpenMode mode) const;

    Ex<std::unique_ptr<IFile>> open_write_(std::string_view path, OpenMode mode) const;

    [[nodiscard]] Ex<void> ensure_dir_(std::string_view rel) const;

    [[nodiscard]] Ex<void> replace_(const RenameFiles& names) const;

    void sync_parent_dir_(std::string_view path) const noexcept;

    [[nodiscard]] Ex<void> remove_(std::string_view rel) const;
    [[nodiscard]] Ex<void> remove_dir_(std::string_view rel) const;
    [[nodiscard]] Ex<void> move_(const MoveNames& names) const;

    StorageRoot root_{};
    std::string root_path_;
    DurableWrite durable_;

    std::unique_ptr<VfsSource> source_;
};

}
