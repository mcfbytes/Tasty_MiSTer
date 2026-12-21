// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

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

    N64DbReader(const svc::Vfs& vfs, std::string_view core_dir) noexcept
        : vfs_(vfs),
          core_dir_(core_dir) {}

    [[nodiscard]] std::optional<n64::DbMatch> scan(const n64::DbKey& key);

    [[nodiscard]] infra::Tally long_lines() const noexcept { return long_lines_; }

private:
    [[nodiscard]] std::optional<n64::DbMatch> scan_file_(
        std::string_view name,
        const n64::DbKey& key
    );

    const svc::Vfs& vfs_;
    std::string_view core_dir_;
    infra::Tally long_lines_{};
    char buf_[kChunkBytes]{};
};

}
