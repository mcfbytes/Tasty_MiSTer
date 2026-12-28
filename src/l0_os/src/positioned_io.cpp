// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/positioned_io.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>

#include "os/timespec.h"

namespace mister::os {

static_assert(sizeof(::off_t) == sizeof(std::int64_t), "_FILE_OFFSET_BITS=64: warnings.cmake");

[[nodiscard]] Ex<infra::ByteCount> pread_at(
    const UniqueFd& fd,
    std::span<std::byte> dst,
    FileOffset at
) noexcept {
    infra::ByteCount done{};
    while (!done.covers(dst)) {
        const std::span<std::byte> rest = done.past_in(dst);
        const ::ssize_t n = ::pread(
            fd.get(),
            rest.data(),
            rest.size(),
            (at + FileSize::of(done)).seek_offset()
        );
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
        }
        if (n == 0)
            break;
        done += infra::ByteCount{static_cast<std::size_t>(n)};
    }
    return done;
}

[[nodiscard]] Ex<infra::ByteCount> pwrite_at(
    const UniqueFd& fd,
    std::span<const std::byte> src,
    FileOffset at
) noexcept {
    infra::ByteCount done{};
    while (!done.covers(src)) {
        const std::span<const std::byte> rest = done.past_in(src);
        const ::ssize_t n = ::pwrite(
            fd.get(),
            rest.data(),
            rest.size(),
            (at + FileSize::of(done)).seek_offset()
        );
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
        }
        if (n == 0) {
            return std::unexpected(done.refusal(Errc::short_write, ERR_SITE()));
        }
        done += infra::ByteCount{static_cast<std::size_t>(n)};
    }
    return done;
}

[[nodiscard]] Ex<void> advise(
    const UniqueFd& fd,
    FileOffset at,
    FileSize len,
    Advice advice
) noexcept {
    const int hint = advice == Advice::Sequential ? POSIX_FADV_SEQUENTIAL : POSIX_FADV_WILLNEED;
    const int rc = ::posix_fadvise(fd.get(), at.seek_offset(), len.seek_length(), hint);
    if (rc != 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), rc));
    return {};
}

[[nodiscard]] Ex<FileSize> file_size(const UniqueFd& fd) noexcept {
    struct stat st{};
    if (::fstat(fd.get(), &st) != 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return FileSize{static_cast<std::uint64_t>(st.st_size)};
}

[[nodiscard]] Ex<void> set_len(const UniqueFd& fd, FileSize size) noexcept {
    if (::ftruncate(fd.get(), size.seek_length()) != 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

[[nodiscard]] Ex<void> cut_to_empty(const UniqueFd& fd) noexcept {
    return set_len(fd, FileSize{});
}

[[nodiscard]] Ex<void> set_modified(const UniqueFd& fd, std::chrono::sys_seconds when) noexcept {
    timespec keep{};
    keep.tv_nsec = UTIME_OMIT;

    const std::array<timespec, 2> times{keep, to_timespec(when.time_since_epoch())};
    if (::futimens(fd.get(), times.data()) != 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

}
