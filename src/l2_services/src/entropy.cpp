// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/entropy.h"

#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/file_create.h"
#include "os/write_all.h"

namespace mister::svc {

[[nodiscard]] Ex<void> read_entropy(std::span<std::uint8_t> out) noexcept {
    const auto fd = os::open_existing("/dev/urandom", os::OpenFlags::read_only());
    if (!fd)
        return std::unexpected(fd.error().refusal(Errc::os, ERR_SITE()));

    const auto got = os::read_all(*fd, std::as_writable_bytes(out));
    if (!got)
        return std::unexpected(got.error());
    if (got->size() != out.size())
        return std::unexpected(Error{Errc::short_read, ERR_SITE(), 0});
    return {};
}

}
