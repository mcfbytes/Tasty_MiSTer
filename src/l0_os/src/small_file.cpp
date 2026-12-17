// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/small_file.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>

#include "infra/prelude.h"
#include "infra/unique_fd.h"
#include "os/write_all.h"

namespace mister::os {

[[nodiscard]] Ex<std::span<char>> read_small_file(const char* path, std::span<char> buf) noexcept {
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    UniqueFd guard{fd};
    const auto got = read_all(guard, std::as_writable_bytes(buf));
    if (!got)
        return std::unexpected(got.error());
    return buf.first(got->size());
}

[[nodiscard]] Ex<void> write_small_file(const char* path, std::string_view text) noexcept {

    constexpr std::size_t kWriteMax = 4096;
    if (text.size() > kWriteMax) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    const int fd = ::open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    UniqueFd guard{fd};

    const ssize_t n = ::write(guard.get(), text.data(), text.size());
    if (n < 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    if (n != std::ssize(text)) {
        return std::unexpected(Error{Errc::short_write, ERR_SITE(), 0});
    }
    return {};
}

}
