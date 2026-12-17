// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::svc {

struct DurabilityLog {
    std::uint64_t file_syncs = 0;
    std::uint64_t dir_syncs = 0;
    std::uint64_t renames = 0;
    infra::Tally dir_sync_failures{};
    std::uint64_t last_file_sync = 0;
    std::uint64_t last_rename = 0;
};

class DurabilityCounters {
    TASTY_SEAT_MEDIATOR(Any, Any);

public:
    DurabilityCounters() = default;
    DurabilityCounters(const DurabilityCounters&) = delete;
    DurabilityCounters& operator=(const DurabilityCounters&) = delete;

    [[nodiscard]] DurabilityLog log() const noexcept;

    void note_file_sync() const noexcept;

    void note_rename() const noexcept;
    void note_dir_sync() const noexcept;
    void note_dir_sync_failure() const noexcept;

private:
    [[nodiscard]] std::uint64_t next_ticket() const noexcept { return ++ticket_; }

    mutable std::atomic<std::uint64_t> ticket_{0};
    mutable std::atomic<std::uint64_t> file_syncs_{0};
    mutable std::atomic<std::uint64_t> dir_syncs_{0};
    mutable std::atomic<std::uint64_t> renames_{0};
    mutable std::atomic<std::uint64_t> last_file_sync_{0};
    mutable std::atomic<std::uint64_t> last_rename_{0};
    mutable std::atomic<std::uint32_t> dir_sync_failures_{0};
};

class DurableWrite {

public:
    explicit DurableWrite(std::string_view root_path);

    [[nodiscard]] Ex<void> replace(std::string_view tmp_rel, std::string_view final_rel) const;

    void sync_parent_dir(std::string_view path) const noexcept;

    void sync_dir_containing(const std::string& abs) const noexcept { sync_dir_of_(abs); }

    [[nodiscard]] DurabilityLog log() const noexcept { return counters_->log(); }

    [[nodiscard]] std::shared_ptr<DurabilityCounters> counters() const noexcept {
        return counters_;
    }

private:
    void sync_dir_of_(const std::string& path) const noexcept;

    std::string root_path_;
    std::shared_ptr<DurabilityCounters> counters_;
};

}
