// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "cores/core_folders.h"
#include "cores/n64/n64_db.h"
#include "cores/n64/n64_db_tags.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/vfs.h"

namespace mister::cores::n64 {

class N64DbReader {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr std::size_t kChunkBytes = 8192;

    N64DbReader(const svc::Vfs& vfs, std::string_view home) noexcept : vfs_(vfs) {
        home_.assign(home);
    }

    [[nodiscard]] std::optional<n64::DbMatch> scan(const n64::DbKey& key);

    [[nodiscard]] infra::Tally long_lines() const noexcept { return long_lines_; }

private:
    [[nodiscard]] std::optional<n64::DbMatch> scan_file_(
        std::string_view path,
        const n64::DbKey& key
    );

    const svc::Vfs& vfs_;
    FolderName home_{};
    infra::Tally long_lines_{};
    char buf_[kChunkBytes]{};
};

}
