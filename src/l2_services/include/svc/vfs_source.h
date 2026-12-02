// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/file.h"
#include "svc/types.h"

namespace mister::svc {

class VfsSource {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    enum class Kind : std::uint8_t { Filesystem, Memory };

    VfsSource() = default;
    VfsSource(const VfsSource&) = delete;
    VfsSource& operator=(const VfsSource&) = delete;
    VfsSource(VfsSource&&) = delete;
    VfsSource& operator=(VfsSource&&) = delete;
    virtual ~VfsSource() = default;

    [[nodiscard]] virtual Kind kind() const noexcept { return Kind::Filesystem; }

    [[nodiscard]] virtual Ex<std::unique_ptr<IFile>> open(
        const std::string& full,
        OpenMode mode
    ) const = 0;

    [[nodiscard]] virtual Ex<std::unique_ptr<IFile>> open_named(
        const std::string& full,
        OpenMode mode
    ) const = 0;

    [[nodiscard]] virtual std::unique_ptr<IFile> open_member_by_crc(
        std::string_view archive,
        Crc32 crc
    ) const = 0;
};

}
