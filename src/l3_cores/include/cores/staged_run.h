// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "infra/seat.h"
#include "os/types.h"
#include "proto/stage_dest.h"
#include "proto/stage_write.h"

namespace mister::cores {

class StagedRun {
    TASTY_SEAT_RESIDENT(Main);

public:
    void add(proto::StageDest dest, std::span<const std::byte> bytes) {
        if (bytes.empty())
            return;
        if (!writes_.empty()) {
            proto::StageWrite& last = writes_.back();
            if (last.dest.advanced(last.len) == dest) {
                last.len = last.len.advance(os::FileSize::of(bytes));
                bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
                return;
            }
        }
        writes_.push_back(proto::StageWrite{.dest = dest, .len = os::FileSize::of(bytes)});
        bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
    }

    [[nodiscard]] bool empty() const noexcept { return writes_.empty(); }

    [[nodiscard]] std::span<const proto::StageWrite> writes() const noexcept { return writes_; }

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept { return bytes_; }

    [[nodiscard]] os::FileSize size() const noexcept { return os::FileSize::of(std::span(bytes_)); }

private:
    std::vector<proto::StageWrite> writes_{};
    std::vector<std::byte> bytes_{};
};

}
