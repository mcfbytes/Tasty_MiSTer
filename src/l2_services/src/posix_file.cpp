// SPDX-License-Identifier: GPL-3.0-or-later
#include "posix_file.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "infra/prelude.h"
#include "os/file_create.h"
#include "os/positioned_io.h"
#include "os/sync.h"
#include "svc/durable_write.h"

namespace mister::svc::detail {

PosixFile::PosixFile(
    UniqueFd fd,
    FileKind kind,
    std::optional<FileSize> fixed_size,
    std::string path,
    bool unlink_at_close,
    std::shared_ptr<DurabilityCounters> counters
)
    : fd_(static_cast<UniqueFd&&>(fd)),
      path_(std::move(path)),
      fixed_size_(fixed_size),
      kind_(kind),
      unlink_at_close_(unlink_at_close),
      counters_(std::move(counters)) {}

PosixFile::~PosixFile() {

    if (unlink_at_close_ && !path_.empty())
        (void)os::remove_file(path_.c_str());
}

Ex<infra::ByteCount> PosixFile::read_at(proto::FileOffset at, std::span<std::byte> dst) {

    return os::pread_at(fd_, dst, at);
}

Ex<infra::ByteCount> PosixFile::write_at(proto::FileOffset at, std::span<const std::byte> src) {
    return os::pwrite_at(fd_, src, at);
}

Ex<FileSize> PosixFile::size() const {

    if (fixed_size_)
        return *fixed_size_;
    return os::file_size(fd_);
}

Ex<void> PosixFile::flush() {

    if (counters_)
        counters_->note_file_sync();
    return os::sync(fd_, os::SyncKind::All);
}

Ex<void> PosixFile::advise(Access a, proto::FileOffset at, FileSize len) {
    return os::advise(fd_, at, len, a);
}

}
