// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/durable_write.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "os/sync.h"
#include "vfs_detail.h"

namespace mister::svc {

DurabilityLog DurabilityCounters::log() const noexcept {
    DurabilityLog out;
    out.file_syncs = file_syncs_.load(std::memory_order_relaxed);
    out.dir_syncs = dir_syncs_.load(std::memory_order_relaxed);
    out.renames = renames_.load(std::memory_order_relaxed);
    out.last_file_sync = last_file_sync_.load(std::memory_order_relaxed);
    out.last_rename = last_rename_.load(std::memory_order_relaxed);
    return out;
}

void DurabilityCounters::note_file_sync() const noexcept {
    last_file_sync_.store(next_ticket(), std::memory_order_relaxed);
    file_syncs_.fetch_add(1, std::memory_order_relaxed);
}

void DurabilityCounters::note_rename() const noexcept {
    last_rename_.store(next_ticket(), std::memory_order_relaxed);
    renames_.fetch_add(1, std::memory_order_relaxed);
}

void DurabilityCounters::note_dir_sync() const noexcept {
    dir_syncs_.fetch_add(1, std::memory_order_relaxed);
}

DurableWrite::DurableWrite(std::string_view root_path)
    : root_path_(root_path),
      counters_(std::make_shared<DurabilityCounters>()) {}

Ex<void> DurableWrite::replace(std::string_view tmp_rel, std::string_view final_rel) const {
    const std::string from = detail::compose(root_path_, tmp_rel);
    const std::string to = detail::compose(root_path_, final_rel);
    if (::rename(from.c_str(), to.c_str()) != 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    counters_->note_rename();

    sync_dir_of_(to);
    return {};
}

void DurableWrite::sync_parent_dir(std::string_view path) const noexcept {
    sync_dir_of_(detail::compose(root_path_, path));
}

void DurableWrite::sync_dir_of_(const std::string& path) const noexcept {

    const std::optional<std::string_view> parent = infra::dirname(path);
    const std::string dir = !parent ? std::string(".")
        : parent->empty()           ? std::string("/")
                                    : std::string(*parent);
    const int dfd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dfd < 0)
        return;
    const UniqueFd handle{dfd};
    if (os::sync(handle, os::SyncKind::All))
        counters_->note_dir_sync();
}

}
